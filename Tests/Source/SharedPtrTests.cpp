// Tests/Source/SharedPtrTests.cpp
#include <atomic>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "DreamSTL/Array.h"
#include "DreamSTL/SharedPtr.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::MakeShared;
using DreamSTL::MakeUnique;
using DreamSTL::SharedPtr;
using DreamSTL::UniquePtr;
using DreamSTL::WeakPtr;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	struct Base
	{
		virtual ~Base() = default;
		virtual int Id() const { return 1; }
	};

	struct Derived : Base
	{
		LifetimeCounter counter{ 5 };         // Derived의 소멸자가 불리지 않으면 누수로 잡힌다
		int Id() const override { return 2; }
	};

	// 가상 소멸자가 없는 부모. 만들 때의 타입을 기억해야만 자식의 소멸자가 불린다
	struct PlainBase { int id = 3; };
	struct PlainDerived : PlainBase { LifetimeCounter counter{ 6 }; };

	struct VirtualDerived : virtual Base { LifetimeCounter counter{ 7 }; };

	struct TaggedDelete
	{
		int tag = 0;
		static inline int lastTag = 0;
		static inline int calls = 0;
		void operator()(LifetimeCounter* _ptr) const noexcept { lastTag = tag; ++calls; delete _ptr; }
	};

	void DeleteWithFunction(LifetimeCounter* _ptr) { delete _ptr; }

	class Forward;                            // 끝까지 정의하지 않는다

	// 엔진처럼 전방 선언만 된 타입의 멤버로 둘 수 있어야 한다
	struct ForwardHolder
	{
		SharedPtr<Forward> shared;
		WeakPtr<Forward> weak;
	};

	using CounterPtr = SharedPtr<LifetimeCounter>;
	using FunctionPtr = void(*)(LifetimeCounter*);

	// 잘못된 사용이 컴파일되지 않는지 확인
	static_assert(sizeof(SharedPtr<int>) == 2 * sizeof(void*) && sizeof(WeakPtr<int>) == 2 * sizeof(void*));
	static_assert(std::is_nothrow_copy_constructible_v<CounterPtr> && std::is_nothrow_copy_assignable_v<CounterPtr>);
	static_assert(std::is_nothrow_move_constructible_v<CounterPtr> && std::is_nothrow_move_assignable_v<CounterPtr>);
	static_assert(!std::is_convertible_v<int*, SharedPtr<int>>);                          // explicit
	static_assert(!std::is_convertible_v<SharedPtr<int>, int>);                           // bool을 거친 변환 금지
	static_assert(std::is_convertible_v<SharedPtr<Derived>, SharedPtr<Base>>);
	static_assert(!std::is_convertible_v<SharedPtr<Base>, SharedPtr<Derived>>);
	static_assert(std::is_convertible_v<SharedPtr<int>, SharedPtr<const int>>);
	static_assert(!std::is_convertible_v<SharedPtr<const int>, SharedPtr<int>>);
	static_assert(std::is_convertible_v<SharedPtr<Derived>, WeakPtr<Base>>);
	static_assert(std::is_convertible_v<WeakPtr<Derived>, WeakPtr<Base>>);
	static_assert(!std::is_convertible_v<WeakPtr<int>, SharedPtr<int>>);                  // 반드시 Lock()을 거친다

	// UniquePtr에서는 임시 객체나 std::move로만 넘어온다. std::shared_ptr로 가는 변환과 섞이지 않는다
	static_assert(std::is_convertible_v<UniquePtr<Derived>, SharedPtr<Base>>);
	static_assert(std::is_convertible_v<UniquePtr<Derived>, std::shared_ptr<Base>>);
	static_assert(!std::is_convertible_v<UniquePtr<Derived>&, SharedPtr<Base>>);
	static_assert(!std::is_convertible_v<UniquePtr<Base>, SharedPtr<Derived>>);
	static_assert(std::is_assignable_v<SharedPtr<Base>&, UniquePtr<Derived>>);
	static_assert(!std::is_constructible_v<SharedPtr<Base>, std::shared_ptr<Base>>);
}

TEST(SharedPtr, DeletesWithLastOwner)
{
	LifetimeScope scope;
	CounterPtr a = MakeShared<LifetimeCounter>(7);
	CHECK(a.IsValid() && a && a->value == 7 && (*a).value == 7);
	CHECK(a.UseCount() == 1);
	{
		CounterPtr b = a;
		CHECK(b == a && a.UseCount() == 2 && b.UseCount() == 2);
	}
	CHECK(a.UseCount() == 1 && LifetimeCounter::alive == 1);
	a.Reset();
	CHECK(a == nullptr && LifetimeCounter::alive == 0);
	CHECK(LifetimeCounter::constructed == 1 && LifetimeCounter::copied == 0 && LifetimeCounter::moved == 0);
}

TEST(SharedPtr, EmptyAndNull)
{
	SharedPtr<int> a;
	SharedPtr<int> b = nullptr;
	SharedPtr<int> c(static_cast<int*>(nullptr));
	CHECK(a == nullptr && nullptr == b && a == b && !c);
	CHECK(a.UseCount() == 0 && c.UseCount() == 0);       // nullptr에는 제어 블록을 만들지 않는다
	SharedPtr<int> copy = a;
	copy.Reset();
	a = MakeShared<int>(3);
	CHECK(a != nullptr && a != b);
	a = nullptr;
	CHECK(!a);

	ForwardHolder holder;
	ForwardHolder holderCopy = holder;
	CHECK(!holderCopy.shared && holderCopy.weak.IsExpired());
}

TEST(SharedPtr, CopyAndMoveAssign)
{
	LifetimeScope scope;
	CounterPtr a = MakeShared<LifetimeCounter>(1);
	CounterPtr b = MakeShared<LifetimeCounter>(2);
	b = a;                            // b의 기존 객체는 삭제되어야 함
	CHECK(LifetimeCounter::alive == 1 && a.UseCount() == 2);

	CounterPtr c = std::move(b);
	CHECK(b == nullptr && b.UseCount() == 0 && c.UseCount() == 2);   // 이동은 카운트를 바꾸지 않는다

	CounterPtr& self = c;
	c = self;
	c = std::move(self);
	CHECK(c == a && c.UseCount() == 2);

	c = std::move(a);                 // 같은 객체를 공유하는 사이의 이동
	CHECK(a == nullptr && c.UseCount() == 1 && c->value == 1);
}

TEST(SharedPtr, ResetAndSwap)
{
	LifetimeScope scope;
	CounterPtr a(new LifetimeCounter(1));
	CounterPtr b = MakeShared<LifetimeCounter>(2);
	a.Swap(b);
	CHECK(a->value == 2 && b->value == 1);
	a.Reset(new LifetimeCounter(3));
	CHECK(a->value == 3 && a.UseCount() == 1 && LifetimeCounter::alive == 2);
	a.Reset(new LifetimeCounter(4), TaggedDelete{ 40 });
	a.Reset();
	a.Reset();                        // 비어 있어도 안전
	CHECK(TaggedDelete::lastTag == 40 && LifetimeCounter::alive == 1);
}

TEST(SharedPtr, RemembersCreatedType)
{
	LifetimeScope scope;
	SharedPtr<Base> base = MakeShared<Derived>();
	CHECK(base->Id() == 2);
	base = SharedPtr<Derived>(new Derived());
	CHECK(LifetimeCounter::alive == 1);
	base.Reset();
	CHECK(LifetimeCounter::alive == 0);

	// 부모에 가상 소멸자가 없어도, void로 바꿔도 만들 때의 타입으로 삭제된다
	SharedPtr<PlainBase> plain(new PlainDerived());
	SharedPtr<void> any = plain;
	plain.Reset();
	CHECK(LifetimeCounter::alive == 1);
	any = MakeShared<PlainDerived>();
	CHECK(LifetimeCounter::alive == 1);
	any.Reset();
	CHECK(LifetimeCounter::alive == 0);
}

TEST(SharedPtr, CustomDeleter)
{
	LifetimeScope scope;
	TaggedDelete::calls = 0;
	{
		CounterPtr a(new LifetimeCounter(1), TaggedDelete{ 10 });
		CounterPtr b = a;
		a.Reset();
		CHECK(TaggedDelete::calls == 0);
	}
	CHECK(TaggedDelete::calls == 1 && TaggedDelete::lastTag == 10);

	CounterPtr f(new LifetimeCounter(2), &DeleteWithFunction);

	// 캡처가 있고 복사할 수 없는 삭제자
	int deleted = 0;
	CounterPtr g(new LifetimeCounter(3), [&deleted, owned = MakeUnique<int>(5)](LifetimeCounter* _ptr)
		{
			deleted += *owned;
			delete _ptr;
		});
	g.Reset();
	CHECK(deleted == 5);

	CounterPtr none(static_cast<LifetimeCounter*>(nullptr), TaggedDelete{ 20 });
	none.Reset();
	CHECK(TaggedDelete::calls == 1);  // nullptr이면 삭제자를 부르지 않는다
}

TEST(SharedPtr, FromUniquePtr)
{
	LifetimeScope scope;
	SharedPtr<Base> shared = MakeUnique<Derived>();
	CHECK(shared->Id() == 2 && shared.UseCount() == 1);
	shared = MakeUnique<Derived>();   // 대입
	CHECK(LifetimeCounter::alive == 1);
	shared = nullptr;
	CHECK(LifetimeCounter::alive == 0);

	UniquePtr<Derived> empty;
	SharedPtr<Base> none = std::move(empty);
	CHECK(none == nullptr && none.UseCount() == 0);

	UniquePtr<LifetimeCounter, TaggedDelete> tagged(new LifetimeCounter(1), TaggedDelete{ 30 });
	CounterPtr fromTagged = std::move(tagged);
	CHECK(tagged == nullptr);
	fromTagged.Reset();
	CHECK(TaggedDelete::lastTag == 30);    // 삭제자도 넘어온다

	UniquePtr<LifetimeCounter, FunctionPtr> function(new LifetimeCounter(2), &DeleteWithFunction);
	CounterPtr fromFunction = std::move(function);
	CHECK(fromFunction->value == 2);

	// 같은 UniquePtr가 std::shared_ptr로도 여전히 넘어간다
	std::shared_ptr<Base> standard = MakeUnique<Derived>();
	CHECK(standard->Id() == 2);
}

TEST(SharedPtr, Aliasing)
{
	LifetimeScope scope;
	SharedPtr<Base> base = MakeShared<Derived>();

	// 엔진의 SharedCast와 같은 방식
	SharedPtr<Derived> derived(base, static_cast<Derived*>(base.Get()));
	CHECK(derived.UseCount() == 2);

	// 멤버를 가리키면서 전체 객체를 살려 둔다
	CounterPtr member(derived, &derived->counter);
	base.Reset();
	derived.Reset();
	CHECK(LifetimeCounter::alive == 1 && member->value == 5 && member.UseCount() == 1);

	SharedPtr<int> value(std::move(member), &member->value);
	CHECK(member == nullptr && value.UseCount() == 1 && *value == 5);

	// 캐스팅이 실패해 nullptr이 되어도 수명은 공유한다
	SharedPtr<Base> failed(value, nullptr);
	value.Reset();
	CHECK(failed == nullptr && failed.UseCount() == 1 && LifetimeCounter::alive == 1);
	failed.Reset();
	CHECK(LifetimeCounter::alive == 0);
}

TEST(SharedPtr, ChainAndReentrantReset)
{
	struct Node
	{
		SharedPtr<Node> next;
		SharedPtr<Node>* owner = nullptr;
		LifetimeCounter counter;
		~Node() { if (owner != nullptr) { CHECK(*owner == nullptr); owner->Reset(); } }
	};
	LifetimeScope scope;
	SharedPtr<Node> head = MakeShared<Node>();
	head->next = MakeShared<Node>();
	head->next->next = MakeShared<Node>();
	head = head->next;                // 옛 head가 들고 있던 값을 대입한다
	CHECK(LifetimeCounter::alive == 2);
	head = std::move(head->next);
	CHECK(LifetimeCounter::alive == 1);

	head->owner = &head;              // 소멸자가 자신을 소유한 SharedPtr를 다시 비운다
	head.Reset();
	CHECK(LifetimeCounter::alive == 0);
}

namespace
{
	struct alignas(64) Aligned
	{
		LifetimeCounter counter{ 8 };
		float values[10] = {};           // 64바이트를 꽉 채운다. 패딩이 생기면 경고(C4324)가 난다
	};

	struct Allocated
	{
		static inline int news = 0;
		int value = 9;
		static void* operator new(std::size_t _size) { ++news; return ::operator new(_size); }
		static void operator delete(void* _ptr) { ::operator delete(_ptr); }
	};

	struct Throwing
	{
		LifetimeCounter counter;
		Throwing() { throw std::runtime_error("constructor"); }
	};

	template<typename T>
	bool IsAligned(const T* _ptr) { return reinterpret_cast<std::uintptr_t>(_ptr) % alignof(T) == 0; }
}

TEST(SharedPtr, OverAligned)
{
	LifetimeScope scope;
	std::vector<SharedPtr<Aligned>> items;    // 우연히 맞는 경우를 거르려고 여러 개 만든다
	bool aligned = true;
	for (int i = 0; i < 16; ++i)
	{
		items.push_back(MakeShared<Aligned>());
		aligned = aligned && IsAligned(items.back().Get());
		items.push_back(SharedPtr<Aligned>(new Aligned()));
		aligned = aligned && IsAligned(items.back().Get());
	}
	CHECK(aligned);
}

TEST(SharedPtr, MakeSharedEmbedsObject)
{
	Allocated::news = 0;
	SharedPtr<Allocated> embedded = MakeShared<Allocated>();
	CHECK(Allocated::news == 0 && embedded->value == 9);   // 객체만 따로 할당하지 않는다
	SharedPtr<Allocated> separate(new Allocated());
	CHECK(Allocated::news == 1);

	SharedPtr<const int> constant = MakeShared<const int>(4);
	CHECK(*constant == 4);
}

TEST(SharedPtr, MakeSharedConstructorThrows)
{
	LifetimeScope scope;
	bool caught = false;
	try { SharedPtr<Throwing> p = MakeShared<Throwing>(); }
	catch (const std::runtime_error&) { caught = true; }
	CHECK(caught);                    // 메모리 누수는 여기서 볼 수 없고, 이미 만든 멤버가 소멸했는지만 본다
}

namespace
{
	struct Queued
	{
		static inline int destroyed = 0;
		static inline int deferred = 0;
		static inline Queued* pending = nullptr;
		virtual ~Queued() { ++destroyed; }
		static void DeferredDestroy(Queued* _object) { ++deferred; pending = _object; }
		static void Flush() { delete pending; pending = nullptr; }
		static void ResetCounters() { destroyed = 0; deferred = 0; }
	};
	struct QueuedChild : Queued {};
}

TEST(SharedPtr, DeferredDestroyFromPointer)
{
	// 따로 할당된 객체는 타입의 DeferredDestroy에 삭제를 맡긴다
	Queued::ResetCounters();
	SharedPtr<Queued> fromPointer(new QueuedChild());
	WeakPtr<Queued> weak = fromPointer;
	fromPointer.Reset();
	CHECK(Queued::deferred == 1 && Queued::destroyed == 0);
	CHECK(weak.IsExpired() && !weak.Lock());   // 삭제를 기다리는 중이어도 되살릴 수 없다
	Queued::Flush();
	CHECK(Queued::destroyed == 1);

	SharedPtr<Queued> fromUnique = MakeUnique<QueuedChild>();
	fromUnique.Reset();
	CHECK(Queued::deferred == 2 && Queued::destroyed == 1);
	Queued::Flush();
	CHECK(Queued::destroyed == 2);
}

TEST(SharedPtr, MakeSharedIgnoresDeferredDestroy)
{
	// 제어 블록 안의 객체는 나중에 delete할 수 없으므로 바로 소멸시킨다
	Queued::ResetCounters();
	SharedPtr<Queued> embedded = MakeShared<QueuedChild>();
	embedded.Reset();
	CHECK(Queued::deferred == 0 && Queued::destroyed == 1);
}

TEST(SharedPtr, HashAndArray)
{
	LifetimeScope scope;
	CounterPtr a = MakeShared<LifetimeCounter>(1);
	CounterPtr b = a;
	const std::hash<CounterPtr> hasher;
	CHECK(hasher(a) == hasher(b) && hasher(a) == std::hash<LifetimeCounter*>{}(a.Get()));
	CHECK(hasher(CounterPtr()) == hasher(nullptr));

	DreamSTL::Array<CounterPtr> items;
	for (int i = 0; i < 20; ++i) items.Add(a);     // 재할당을 여러 번 거친다
	CHECK(a.UseCount() == 22);
	items.RemoveAt(3);
	CHECK(a.UseCount() == 21);
	items.Clear();
	CHECK(a.UseCount() == 2);
}

TEST(WeakPtr, LockAndExpire)
{
	LifetimeScope scope;
	WeakPtr<LifetimeCounter> weak;
	CHECK(weak.IsExpired() && weak.Lock() == nullptr);

	CounterPtr shared = MakeShared<LifetimeCounter>(1);
	weak = shared;
	CHECK(!weak.IsExpired() && shared.UseCount() == 1);    // 소유하지 않는다
	{
		CounterPtr locked = weak.Lock();
		CHECK(locked == shared && shared.UseCount() == 2);
		shared.Reset();
		CHECK(LifetimeCounter::alive == 1);                // Lock한 쪽이 살려 둔다
	}
	CHECK(LifetimeCounter::alive == 0);                    // WeakPtr가 남아 있어도 객체는 소멸한다
	CHECK(weak.IsExpired() && weak.Lock() == nullptr);
}

TEST(WeakPtr, CopyMoveResetSwap)
{
	LifetimeScope scope;
	SharedPtr<Derived> a = MakeShared<Derived>();
	SharedPtr<Derived> b(new Derived());
	WeakPtr<Derived> weakA = a;
	WeakPtr<Derived> weakB = b;
	weakA.Swap(weakB);
	CHECK(weakA.Lock() == b && weakB.Lock() == a);

	WeakPtr<Base> base = weakB;       // Derived -> Base
	WeakPtr<Base> moved = std::move(weakB);
	CHECK(weakB.IsExpired() && base.Lock() == a && moved.Lock() == a);

	WeakPtr<Base>& self = moved;
	moved = self;
	moved = std::move(self);
	CHECK(moved.Lock() == a);

	moved.Reset();
	moved.Reset();
	CHECK(moved.IsExpired() && a.UseCount() == 1);
	b.Reset();
	CHECK(weakA.IsExpired());
}

TEST(WeakPtr, VirtualBaseAfterExpire)
{
	// 가상 상속한 부모로 바꿀 때 이미 죽은 객체를 읽지 않아야 한다 (어기면 ASan이 잡는다)
	LifetimeScope scope;
	SharedPtr<VirtualDerived> shared(new VirtualDerived());
	WeakPtr<VirtualDerived> weak = shared;
	WeakPtr<Base> alive = weak;
	CHECK(alive.Lock() == shared);
	shared.Reset();
	WeakPtr<Base> copied = weak;
	WeakPtr<Base> moved = std::move(weak);
	CHECK(copied.IsExpired() && moved.IsExpired() && !copied.Lock());
}

TEST(WeakPtr, LockInsideDestructor)
{
	// 소멸자가 도는 동안에는 이미 카운트가 0이라 Lock이 되살리지 못한다
	struct Observed
	{
		WeakPtr<Observed> self;
		bool* resurrected;
		explicit Observed(bool* _resurrected) : resurrected(_resurrected) {}
		~Observed() { *resurrected = self.Lock().IsValid(); }
	};
	bool resurrected = true;
	SharedPtr<Observed> p = MakeShared<Observed>(&resurrected);
	p->self = p;
	p.Reset();
	CHECK(!resurrected);
}

// ---------------------------------------------------------------- 여러 스레드
// CHECK와 LifetimeCounter는 스레드에 안전하지 않다. 스레드 안에서는 원자 변수에만 적고, 모두 끝난 뒤에 검사한다.

namespace
{
	struct ThreadPayload
	{
		static constexpr int AliveMark = 0x5A5A5A5A;
		static inline std::atomic<int> alive = 0;
		static inline std::atomic<int> destroyed = 0;

		std::atomic<int> mark = AliveMark;

		ThreadPayload() { ++alive; }
		~ThreadPayload() { mark = 0; --alive; ++destroyed; }

		static void ResetCounters() { alive = 0; destroyed = 0; }
	};

	constexpr int ThreadCount = 8;

	// 모든 스레드가 준비된 뒤 한꺼번에 시작시켜 최대한 겹치게 한다
	template<typename Func>
	void RunThreads(Func _func)
	{
		std::atomic<bool> start = false;
		std::vector<std::thread> threads;
		for (int i = 0; i < ThreadCount; ++i)
		{
			threads.emplace_back([&start, &_func, i]
				{
					while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
					_func(i);
				});
		}
		start.store(true, std::memory_order_release);
		for (std::thread& thread : threads) thread.join();
	}
}

TEST(SharedPtr, ThreadsCopyAndRelease)
{
	ThreadPayload::ResetCounters();
	std::atomic<int> errors = 0;
	{
		SharedPtr<ThreadPayload> shared = MakeShared<ThreadPayload>();
		const WeakPtr<ThreadPayload> weak = shared;
		RunThreads([&](int)
			{
				for (int i = 0; i < 50000; ++i)
				{
					SharedPtr<ThreadPayload> copy = shared;
					SharedPtr<ThreadPayload> second = copy;
					WeakPtr<ThreadPayload> weakCopy = weak;
					SharedPtr<ThreadPayload> locked = weakCopy.Lock();
					copy.Reset();
					if (!locked || locked->mark != ThreadPayload::AliveMark) ++errors;
				}
			});
		CHECK(shared.UseCount() == 1);     // 하나라도 빠뜨렸으면 1이 아니다
		CHECK(ThreadPayload::alive == 1);
	}
	CHECK(errors == 0 && ThreadPayload::alive == 0 && ThreadPayload::destroyed == 1);
}

TEST(WeakPtr, ThreadsLockWhileLastOwnerReleases)
{
	// 마지막 SharedPtr가 사라지는 순간과 Lock을 겹치게 한다. 객체를 매번 새로 만들어 그 순간을 여러 번 만든다
	constexpr int Rounds = 3000;
	ThreadPayload::ResetCounters();
	std::atomic<int> errors = 0;

	for (const bool embedded : { true, false })
	{
		std::vector<SharedPtr<ThreadPayload>> owners(Rounds);
		std::vector<std::vector<WeakPtr<ThreadPayload>>> weaks(ThreadCount);
		for (SharedPtr<ThreadPayload>& owner : owners)
		{
			owner = embedded ? MakeShared<ThreadPayload>() : SharedPtr<ThreadPayload>(new ThreadPayload());
			for (auto& list : weaks) list.push_back(owner);
		}

		std::atomic<int> current = 0;      // 스레드들이 같은 객체에 모이게 맞춘다
		std::atomic<int> arrived = 0;
		RunThreads([&](int _index)
			{
				for (int round = 0; round < Rounds; ++round)
				{
					if (++arrived == ThreadCount) { arrived = 0; ++current; }
					while (current.load() <= round) std::this_thread::yield();

					WeakPtr<ThreadPayload>& weak = weaks[static_cast<std::size_t>(_index)][static_cast<std::size_t>(round)];
					if (_index == 0)
					{
						owners[static_cast<std::size_t>(round)].Reset();
					}
					else
					{
						bool expired = false;
						for (int i = 0; i < 20; ++i)
						{
							SharedPtr<ThreadPayload> locked = weak.Lock();
							if (locked && locked->mark != ThreadPayload::AliveMark) ++errors;   // 죽은 객체를 얻음
							if (locked && expired) ++errors;                                    // 되살아남
							if (!locked) expired = true;
						}
					}
					weak.Reset();          // 제어 블록 해제도 여러 스레드가 겹친다
				}
			});
	}
	CHECK(errors == 0);
	CHECK(ThreadPayload::alive == 0 && ThreadPayload::destroyed == 2 * Rounds);
}

TEST(SharedPtr, ThreadsSeeWritesBeforeDestroy)
{
	// 각 스레드가 놓기 직전에 쓴 (원자적이지 않은) 값을 소멸자가 모두 보아야 한다
	struct Slots
	{
		int values[ThreadCount] = {};
		int* sum;
		explicit Slots(int* _sum) : sum(_sum) {}
		~Slots() { for (const int value : values) *sum += value; }
	};
	bool allSeen = true;
	for (int round = 0; round < 200; ++round)
	{
		int sum = 0;
		std::vector<SharedPtr<Slots>> owners(ThreadCount, MakeShared<Slots>(&sum));
		RunThreads([&](int _index)
			{
				SharedPtr<Slots> mine = std::move(owners[static_cast<std::size_t>(_index)]);
				mine->values[_index] = 1;
			});
		allSeen = allSeen && sum == ThreadCount;
	}
	CHECK(allSeen);
}
