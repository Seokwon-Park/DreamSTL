// Tests/Source/UniquePtrTests.cpp
#include <type_traits>
#include <utility>

#include "DreamSTL/Algorithm.h"
#include "DreamSTL/Array.h"
#include "DreamSTL/UniquePtr.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::MakeUnique;
using DreamSTL::UniquePtr;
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

	struct TaggedDelete
	{
		int tag = 0;
		static inline int lastTag = 0;
		void operator()(LifetimeCounter* _ptr) const noexcept { lastTag = tag; delete _ptr; }
	};

	void DeleteWithFunction(LifetimeCounter* _ptr) { delete _ptr; }

	using CounterPtr = UniquePtr<LifetimeCounter>;
	using FunctionPtr = UniquePtr<LifetimeCounter, void(*)(LifetimeCounter*)>;

	// 잘못된 사용이 컴파일되지 않는지 확인
	static_assert(!std::is_copy_constructible_v<CounterPtr> && !std::is_copy_assignable_v<CounterPtr>);
	static_assert(std::is_nothrow_move_constructible_v<CounterPtr> && std::is_nothrow_move_assignable_v<CounterPtr>);
	static_assert(!std::is_convertible_v<int*, UniquePtr<int>>);                          // explicit
	static_assert(!std::is_convertible_v<UniquePtr<int>, int>);                           // bool을 거친 변환 금지
	static_assert(std::is_convertible_v<UniquePtr<Derived>, UniquePtr<Base>>);
	static_assert(!std::is_convertible_v<UniquePtr<Base>, UniquePtr<Derived>>);
	static_assert(!std::is_default_constructible_v<FunctionPtr>);                         // 삭제자를 꼭 넘겨야 함
}

TEST(UniquePtr, DeletesOnce)
{
	LifetimeScope scope;
	{
		CounterPtr p = MakeUnique<LifetimeCounter>(7);
		CHECK(p.IsValid() && p);
		CHECK(p->value == 7 && (*p).value == 7);
		CHECK(LifetimeCounter::alive == 1);
	}
	CHECK(LifetimeCounter::alive == 0);
}

TEST(UniquePtr, EmptyAndNull)
{
	UniquePtr<int> a;
	UniquePtr<int> b = nullptr;
	CHECK(a == nullptr && nullptr == b && a == b);
	CHECK(!a && a.Get() == nullptr);
	a = MakeUnique<int>(3);
	CHECK(a != nullptr && a != b);
}

TEST(UniquePtr, MoveTransfersOwnership)
{
	LifetimeScope scope;
	CounterPtr a = MakeUnique<LifetimeCounter>(1);
	LifetimeCounter* raw = a.Get();
	CounterPtr b(std::move(a));
	CHECK(a == nullptr && b.Get() == raw);

	CounterPtr c = MakeUnique<LifetimeCounter>(2);
	c = std::move(b);                 // c의 기존 객체는 삭제되어야 함
	CHECK(b == nullptr && c.Get() == raw);
	CHECK(LifetimeCounter::alive == 1);

	CounterPtr& self = c;
	c = std::move(self);              // 자기 대입
	CHECK(c.Get() == raw && LifetimeCounter::alive == 1);

	c = nullptr;
	CHECK(LifetimeCounter::alive == 0);
}

TEST(UniquePtr, ReleaseResetSwap)
{
	LifetimeScope scope;
	CounterPtr a = MakeUnique<LifetimeCounter>(1);
	LifetimeCounter* raw = a.Release();
	CHECK(a == nullptr && LifetimeCounter::alive == 1);   // 삭제하지 않음
	a.Reset(raw);
	CHECK(a.Get() == raw);

	CounterPtr b = MakeUnique<LifetimeCounter>(2);
	a.Swap(b);
	CHECK(a->value == 2 && b->value == 1);
	a.Reset();
	a.Reset();                        // 비어 있어도 안전
	CHECK(LifetimeCounter::alive == 1);
}

TEST(UniquePtr, DerivedToBase)
{
	LifetimeScope scope;
	UniquePtr<Base> base = MakeUnique<Derived>();
	CHECK(base->Id() == 2);
	base = MakeUnique<Derived>();
	CHECK(LifetimeCounter::alive == 1);
	base.Reset();
	CHECK(LifetimeCounter::alive == 0);
}

TEST(UniquePtr, ResetSeenFromDestructor)
{
	// 소멸자가 자신을 소유한 UniquePtr를 다시 비우는 경우. 두 번 삭제하면 안 된다
	struct Node
	{
		UniquePtr<Node>* owner;
		int* deleted;
		Node(UniquePtr<Node>* _owner, int* _deleted) : owner(_owner), deleted(_deleted) {}
		~Node() { ++*deleted; CHECK(*owner == nullptr); owner->Reset(); }
	};
	int deleted = 0;
	UniquePtr<Node> p;
	p.Reset(new Node(&p, &deleted));
	p.Reset();
	CHECK(deleted == 1);
}

TEST(UniquePtr, CustomDeleter)
{
	LifetimeScope scope;
	using TaggedPtr = UniquePtr<LifetimeCounter, TaggedDelete>;
	TaggedPtr a(new LifetimeCounter(1), TaggedDelete{ 10 });
	TaggedPtr b(new LifetimeCounter(2), TaggedDelete{ 20 });
	a = std::move(b);
	CHECK(TaggedDelete::lastTag == 10);   // 기존 객체는 기존 삭제자로
	a.Reset();
	CHECK(TaggedDelete::lastTag == 20);   // 옮겨온 객체는 같이 온 삭제자로

	FunctionPtr f(new LifetimeCounter(3), &DeleteWithFunction);
	CHECK(LifetimeCounter::alive == 1);
}

TEST(UniquePtr, InsideArray)
{
	LifetimeScope scope;
	DreamSTL::Array<CounterPtr> items;
	for (int i = 0; i < 20; ++i) items.Add(MakeUnique<LifetimeCounter>((i * 7) % 20));   // 재할당을 여러 번 거친다
	CHECK(LifetimeCounter::alive == 20);

	DreamSTL::Sort(items.Data(), items.Data() + items.Size(),
		[](const CounterPtr& _a, const CounterPtr& _b) { return _a->value < _b->value; });
	bool sorted = true;
	for (int i = 0; i < 20; ++i) sorted = sorted && items[static_cast<unsigned>(i)]->value == i;
	CHECK(sorted);
	CHECK(LifetimeCounter::moved == 0 && LifetimeCounter::copied == 0);   // 포인터만 움직임

	items.RemoveAt(3);
	CHECK(LifetimeCounter::alive == 19);
}

namespace
{
	struct Queued
	{
		static inline int destroyed = 0;
		static inline Queued* pending = nullptr;
		virtual ~Queued() { ++destroyed; }
		static void DeferredDestroy(Queued* _object) { pending = _object; }
	};
	struct QueuedChild : Queued {};
}

TEST(UniquePtr, DeferredDestroy)
{
	Queued::destroyed = 0;
	{
		UniquePtr<QueuedChild> child = MakeUnique<QueuedChild>();   // 부모의 DeferredDestroy를 물려받는다
	}
	CHECK(Queued::destroyed == 0);     // 바로 삭제하지 않고
	CHECK(Queued::pending != nullptr); // 타입에 맡겼다
	delete Queued::pending;
	Queued::pending = nullptr;
	CHECK(Queued::destroyed == 1);
}

TEST(UniquePtr, ToSharedPtr)
{
	LifetimeScope scope;
	std::shared_ptr<Base> shared = MakeUnique<Derived>();
	CHECK(shared->Id() == 2 && LifetimeCounter::alive == 1);
	shared = MakeUnique<Derived>();    // 대입
	CHECK(LifetimeCounter::alive == 1);
	shared = nullptr;
	CHECK(LifetimeCounter::alive == 0);

	UniquePtr<Derived> empty;
	std::shared_ptr<Base> none = std::move(empty);
	CHECK(none == nullptr && none.use_count() == 0);

	std::shared_ptr<Queued> queued = MakeUnique<QueuedChild>();
	Queued::destroyed = 0;
	queued.reset();
	CHECK(Queued::destroyed == 0 && Queued::pending != nullptr);   // 삭제자도 넘어간다
	delete Queued::pending;
	Queued::pending = nullptr;
}
