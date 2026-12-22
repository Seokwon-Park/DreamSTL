// Tests/Source/ListTests.cpp
#ifdef _MSC_VER
	#pragma warning(disable : 4324) // 정렬용 패딩 경고. OverAlignedNode 테스트에서 일부러 만든다
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <list>
#include <random>
#include <string>
#include <utility>

#include "DreamSTL/List.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::List;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	// 할당과 해제의 횟수, 바이트 수가 맞는지 세는 할당자
	struct CountingAllocator : DreamSTL::DefaultAllocator
	{
		static inline int allocations = 0;
		static inline int liveBlocks = 0;
		static inline long long liveBytes = 0;

		static void Reset() { allocations = 0; liveBlocks = 0; liveBytes = 0; }

		[[nodiscard]] void* Allocate(std::size_t _bytes, std::size_t _alignment)
		{
			++allocations;
			++liveBlocks;
			liveBytes += static_cast<long long>(_bytes);
			return DefaultAllocator::Allocate(_bytes, _alignment);
		}

		void Deallocate(void* _ptr, std::size_t _bytes, std::size_t _alignment) noexcept
		{
			--liveBlocks;
			liveBytes -= static_cast<long long>(_bytes);
			DefaultAllocator::Deallocate(_ptr, _bytes, _alignment);
		}
	};
}

TEST(List, DefaultIsEmpty)
{
	CountingAllocator::Reset();
	List<int, CountingAllocator> list;
	CHECK(list.IsEmpty());
	CHECK(list.Size() == 0);
	CHECK(CountingAllocator::allocations == 0);   // 센티넬은 List 안에 있어 할당이 없다
}

TEST(List, DestructorFreesEveryNode)
{
	LifetimeScope scope;
	CountingAllocator::Reset();
	{
		List<LifetimeCounter, CountingAllocator> list = { 1, 2, 3 };
		CHECK(list.Size() == 3);
		CHECK(LifetimeCounter::alive == 3);
		CHECK(CountingAllocator::allocations == 3);
	}
	CHECK(LifetimeCounter::alive == 0);
	CHECK(CountingAllocator::liveBlocks == 0);
	CHECK(CountingAllocator::liveBytes == 0);
}

TEST(List, ClearCanRunTwice)
{
	LifetimeScope scope;
	CountingAllocator::Reset();
	List<LifetimeCounter, CountingAllocator> list = { 1, 2, 3 };

	list.Clear();
	CHECK(list.IsEmpty());
	CHECK(LifetimeCounter::alive == 0);
	CHECK(CountingAllocator::liveBlocks == 0);

	list.Clear();                     // 센티넬 링크가 복구되지 않으면 해제된 노드를 다시 밟는다
	CHECK(list.IsEmpty());
	CHECK(CountingAllocator::liveBlocks == 0);
}

TEST(List, StringNodes)
{
	List<std::string> list = { std::string(100, 'a'), std::string(100, 'b') };
	CHECK(list.Size() == 2);
	list.Clear();
	CHECK(list.IsEmpty());
}

namespace
{
	// 앞에서부터, 뒤에서부터 모두 돌아보며 내용과 크기를 확인한다.
	// next와 prev 중 한쪽 링크만 틀려도 실패한다.
	template<typename T, typename Allocator, typename Expected>
	bool Matches(const List<T, Allocator>& _list, const Expected& _expected)
	{
		return _list.Size() == _expected.size()
			&& std::equal(_list.begin(), _list.end(), _expected.begin(), _expected.end())
			&& std::equal(_list.rbegin(), _list.rend(), std::rbegin(_expected), std::rend(_expected));
	}

	template<typename T, typename Allocator>
	bool Is(const List<T, Allocator>& _list, std::initializer_list<int> _expected)
	{
		return Matches(_list, _expected);
	}
}

TEST(List, AddBothEnds)
{
	LifetimeScope scope;
	List<LifetimeCounter> list;
	LifetimeCounter& added = list.Add(2);
	CHECK(&added == &list.Last());
	list.Add(3);
	list.AddFirst(1);
	list.EmplaceFirst(0);
	list.Emplace(4);
	CHECK(Is(list, { 0, 1, 2, 3, 4 }));
	CHECK(list.First() == 0 && list.Last() == 4);
}

TEST(List, InsertAndRemoveAt)
{
	LifetimeScope scope;
	List<LifetimeCounter> list = { 1, 3 };
	auto it = list.Insert(++list.begin(), 2);
	CHECK(*it == 2);
	list.Insert(list.end(), 4);
	CHECK(Is(list, { 1, 2, 3, 4 }));

	it = list.RemoveAt(it);           // 가운데: 다음 원소를 돌려준다
	CHECK(*it == 3);
	it = list.RemoveAt(list.begin());
	CHECK(it == list.begin());
	it = list.RemoveAt(--list.end());
	CHECK(it == list.end());
	CHECK(Is(list, { 3 }));
	CHECK(LifetimeCounter::alive == 1);
}

TEST(List, PopBothEnds)
{
	LifetimeScope scope;
	List<LifetimeCounter> list = { 1, 2, 3, 4 };
	list.Pop();
	list.PopFirst();
	CHECK(Is(list, { 2, 3 }));
	list.Pop();
	list.Pop();
	CHECK(list.IsEmpty() && list.begin() == list.end());
	list.Add(5);                      // 비운 뒤에도 다시 쓸 수 있어야 함
	CHECK(Is(list, { 5 }));
}

TEST(List, IteratorsStayValid)
{
	// List의 가장 큰 장점: 다른 원소를 넣고 빼도 기존 원소의 주소가 바뀌지 않는다
	List<int> list = { 1, 2, 3 };
	auto second = ++list.begin();
	const int* address = &*second;
	for (int i = 0; i < 100; ++i) { list.Add(100 + i); list.AddFirst(100 + i); }
	while (list.First() != 2) list.PopFirst();
	CHECK(&*second == address);
	CHECK(second == list.begin());
}

TEST(List, RemoveOwnElement)
{
	// 지울 값으로 리스트 자신의 원소를 넘기는 경우
	LifetimeScope scope;
	List<LifetimeCounter> list = { 1, 2, 1, 3, 1 };
	CHECK(list.Remove(list.First()) == 3);
	CHECK(Is(list, { 2, 3 }));
	CHECK(list.Remove(LifetimeCounter(9)) == 0);
	CHECK(LifetimeCounter::alive == 2);
}

TEST(List, CopyIsDeep)
{
	LifetimeScope scope;
	List<LifetimeCounter> a = { 1, 2, 3 };
	List<LifetimeCounter> b(a);
	b.First().value = 9;
	CHECK(Is(a, { 1, 2, 3 }));
	CHECK(Is(b, { 9, 2, 3 }));

	a = b;
	CHECK(a == b);
	const List<LifetimeCounter>& self = a;
	a = self;                         // 자기 대입
	CHECK(Is(a, { 9, 2, 3 }));

	a = { 4, 5 };
	CHECK(Is(a, { 4, 5 }));
	CHECK(!(a == b));
}

TEST(List, MoveOnlyRelinks)
{
	LifetimeScope scope;
	CountingAllocator::Reset();
	{
		List<LifetimeCounter, CountingAllocator> a = { 1, 2, 3 };
		const LifetimeCounter* first = &a.First();
		const int allocations = CountingAllocator::allocations;
		LifetimeCounter::ResetCounters();
		LifetimeCounter::alive = 3;

		List<LifetimeCounter, CountingAllocator> b(std::move(a));
		CHECK(Is(b, { 1, 2, 3 }));
		CHECK(&b.First() == first);
		CHECK(a.IsEmpty() && a.begin() == a.end());
		a.Add(7);                     // 비워진 쪽도 다시 쓸 수 있어야 함

		a = std::move(b);             // 기존 원소 7은 파괴되어야 함
		CHECK(Is(a, { 1, 2, 3 }));
		CHECK(b.IsEmpty());
		CHECK(LifetimeCounter::moved == 1 && LifetimeCounter::copied == 0);
		CHECK(LifetimeCounter::alive == 3);
		CHECK(CountingAllocator::allocations == allocations + 1);   // 7을 넣을 때 한 번뿐
	}
	CHECK(CountingAllocator::liveBlocks == 0 && CountingAllocator::liveBytes == 0);
}

TEST(List, MoveAndSwapEmpty)
{
	List<int> empty;
	List<int> moved(std::move(empty));
	CHECK(moved.IsEmpty() && moved.begin() == moved.end());

	List<int> a = { 1, 2 };
	a.Swap(moved);
	CHECK(a.IsEmpty() && a.begin() == a.end());
	CHECK(Is(moved, { 1, 2 }));

	List<int> b = { 3, 4, 5 };
	b.Swap(moved);
	CHECK(Is(b, { 1, 2 }));
	CHECK(Is(moved, { 3, 4, 5 }));
	b.Swap(b);
	CHECK(Is(b, { 1, 2 }));
}

TEST(List, CountConstructorAndFind)
{
	List<int> list(3, 7);
	CHECK(Is(list, { 7, 7, 7 }));
	List<int> none(0, 7);
	CHECK(none.IsEmpty());

	list.Add(8);
	CHECK(list.Find(7) == list.begin());
	CHECK(list.Find(8) == --list.end());
	CHECK(list.Find(9) == list.end());
	const List<int>& constList = list;
	CHECK(constList.Contains(8) && !constList.Contains(9));
	CHECK(constList.First() == 7 && constList.Last() == 8);
}

TEST(List, OverAlignedNode)
{
	struct alignas(64) Aligned { int x = 0; };
	List<Aligned> list;
	bool ok = true;
	for (int i = 0; i < 20; ++i)
	{
		ok = ok && reinterpret_cast<std::uintptr_t>(&list.Emplace()) % 64 == 0;
	}
	CHECK(ok);
}

TEST(List, RandomOperationsMatchStdList)
{
	// 같은 연산을 std::list에도 똑같이 하고 매번 결과를 비교한다
	LifetimeScope scope;
	std::mt19937 random(2024);
	List<LifetimeCounter> list;
	std::list<int> expected;
	bool ok = true;

	for (int step = 0; step < 5000 && ok; ++step)
	{
		const int value = static_cast<int>(random() % 20);
		const unsigned offset = static_cast<unsigned>(random() % (expected.size() + 1));
		auto it = std::next(list.begin(), offset);
		auto expectedIt = std::next(expected.begin(), offset);

		switch (random() % 8)
		{
		case 0: list.Add(value); expected.push_back(value); break;
		case 1: list.AddFirst(value); expected.push_front(value); break;
		case 2:
		case 3: list.Insert(it, value); expected.insert(expectedIt, value); break;
		case 4:
		case 5:
			if (expectedIt != expected.end()) { list.RemoveAt(it); expected.erase(expectedIt); }
			break;
		case 6:
			if (!expected.empty()) { list.Pop(); expected.pop_back(); }
			break;
		case 7:
			if (step % 10 == 0) ok = ok && list.Remove(value) == expected.remove(value);
			break;
		}
		ok = ok && Matches(list, expected);
	}
	CHECK(ok);
	CHECK(LifetimeCounter::alive == static_cast<int>(expected.size()));
}

TEST(List, Reverse)
{
	List<int> list;
	list.Reverse();
	CHECK(list.IsEmpty() && list.begin() == list.end());
	list.Add(1);
	list.Reverse();
	CHECK(Is(list, { 1 }));
	list = { 1, 2, 3, 4 };
	const int* first = &list.First();
	list.Reverse();
	CHECK(Is(list, { 4, 3, 2, 1 }));
	CHECK(&list.Last() == first);     // 값이 아니라 노드가 움직임
}

TEST(List, Splice)
{
	LifetimeScope scope;
	CountingAllocator::Reset();
	{
		using CountedList = List<LifetimeCounter, CountingAllocator>;
		CountedList a = { 1, 4 };
		CountedList b = { 2, 3 };
		const LifetimeCounter* moved = &b.First();
		const int allocations = CountingAllocator::allocations;

		a.Splice(++a.begin(), b);     // 가운데
		CHECK(Is(a, { 1, 2, 3, 4 }));
		CHECK(b.IsEmpty() && b.begin() == b.end());
		CHECK(&*++a.begin() == moved);

		a.Splice(a.begin(), b);       // 빈 리스트를 옮기면 그대로
		CHECK(Is(a, { 1, 2, 3, 4 }));
		b.Splice(b.end(), a);         // 빈 리스트로 옮기기
		CHECK(Is(b, { 1, 2, 3, 4 }) && a.IsEmpty());
		CHECK(CountingAllocator::allocations == allocations);
	}
	CHECK(CountingAllocator::liveBlocks == 0);
}

TEST(List, SortMatchesStdList)
{
	std::mt19937 random(77);
	bool ascending = true, descending = true;
	for (int n = 0; n < 200; ++n)
	{
		List<int> list;
		std::list<int> expected;
		for (int i = 0; i < n; ++i)
		{
			const int value = static_cast<int>(random() % 50);
			list.Add(value);
			expected.push_back(value);
		}
		list.Sort();
		expected.sort();
		ascending = ascending && Matches(list, expected);
		list.Sort(std::greater<>());
		expected.sort(std::greater<>());
		descending = descending && Matches(list, expected);
	}
	CHECK(ascending);
	CHECK(descending);
}

TEST(List, SortIsStableAndKeepsNodes)
{
	// 십의 자리로만 비교한다. 일의 자리는 넣은 순서 그대로여야 함
	List<int> list = { 21, 11, 22, 12, 23, 13 };
	const int* address = &list.First();
	list.Sort([](int _a, int _b) { return _a / 10 < _b / 10; });
	CHECK(Is(list, { 11, 12, 13, 21, 22, 23 }));
	CHECK(&*list.Find(21) == address);
}

TEST(List, SortDoesNotCopyOrMove)
{
	LifetimeScope scope;
	List<LifetimeCounter> list = { 3, 1, 2 };
	const int copied = LifetimeCounter::copied, moved = LifetimeCounter::moved;
	list.Sort();
	CHECK(Is(list, { 1, 2, 3 }));
	CHECK(LifetimeCounter::copied == copied && LifetimeCounter::moved == moved);
}

TEST(List, SortSurvivesThrowingCompare)
{
	LifetimeScope scope;
	List<LifetimeCounter> list;
	for (int i = 0; i < 50; ++i) list.Add(LifetimeCounter((i * 37) % 50));
	int calls = 0;
	bool thrown = false;
	try
	{
		list.Sort([&](const LifetimeCounter& _a, const LifetimeCounter& _b) { if (++calls == 100) throw 1; return _a < _b; });
	}
	catch (int) { thrown = true; }
	CHECK(thrown);
	CHECK(std::distance(list.begin(), list.end()) == 50);
	CHECK(std::distance(list.rbegin(), list.rend()) == 50);
	list.Sort();
	CHECK(std::is_sorted(list.begin(), list.end()));
}
