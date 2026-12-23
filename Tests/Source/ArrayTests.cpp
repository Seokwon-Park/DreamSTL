// Tests/Source/ArrayTests.cpp
// Array 동작 테스트.
//   - int 테스트: memcpy(trivially copyable) 경로
//   - LifetimeCounter 테스트: 원소를 하나씩 생성/이동/파괴하는 경로 + 누수/이중 파괴 검사
#include <algorithm>
#include <utility>

#include "DreamSTL/Array.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::Array;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

// ---------------------------------------------------------------- 생성

TEST(Array, DefaultIsEmpty)
{
	Array<int> a;
	CHECK(a.IsEmpty());
	CHECK(a.Size() == 0);
	CHECK(a.Capacity() == 0);
	CHECK(a.Data() == nullptr);
	CHECK(a.begin() == a.end());
}

TEST(Array, CountConstructor)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a(5);
	CHECK(a.Size() == 5);
	CHECK(a.Capacity() >= 5);
	CHECK(LifetimeCounter::alive == 5);
	CHECK(a[4] == 0);
}

TEST(Array, CountValueConstructor)
{
	Array<int> a(3, 7);
	REQUIRE(a.Size() == 3);
	CHECK(a[0] == 7 && a[1] == 7 && a[2] == 7);
}

TEST(Array, InitializerList)
{
	Array<int> a = { 1, 2, 3 };
	REQUIRE(a.Size() == 3);
	CHECK(a[0] == 1 && a[1] == 2 && a[2] == 3);
	CHECK(a.First() == 1);
	CHECK(a.Last() == 3);
}

// ---------------------------------------------------------------- 복사 / 이동

TEST(Array, CopyIsDeep)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3 };
	Array<LifetimeCounter> b(a);

	REQUIRE(b.Size() == 3);
	CHECK(b.Data() != a.Data());      // 버퍼를 공유하면 안 됨
	b[0].value = 100;
	CHECK(a[0] == 1);                 // 원본은 그대로
	CHECK(a == Array<LifetimeCounter>({ 1, 2, 3 }));
}

TEST(Array, MoveLeavesSourceEmpty)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3 };
	const LifetimeCounter* oldData = a.Data();

	Array<LifetimeCounter> b(std::move(a));
	CHECK(b.Data() == oldData);       // 포인터만 가져옴
	CHECK(b.Size() == 3);
	CHECK(a.IsEmpty());
	CHECK(a.Data() == nullptr);
	CHECK(LifetimeCounter::moved == 0); // 원소 하나하나를 옮기면 안 됨
}

TEST(Array, CopyAssign)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3 };
	Array<LifetimeCounter> b = { 9 };
	b = a;
	CHECK(b == a);

	const Array<LifetimeCounter>& self = b;
	b = self;                         // 자기 대입
	CHECK(b == a);
}

TEST(Array, MoveAssign)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3 };
	Array<LifetimeCounter> b = { 9, 9 };
	b = std::move(a);                 // b의 기존 원소 2개는 파괴되어야 함
	CHECK(b.Size() == 3);
	CHECK(a.IsEmpty());
}

TEST(Array, InitializerListAssign)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3, 4, 5 };
	a = { 7, 8 };                     // 줄어드는 경우
	CHECK(a == Array<LifetimeCounter>({ 7, 8 }));
	a = { 1, 2, 3, 4, 5, 6, 7, 8 };   // 용량보다 커지는 경우
	CHECK(a.Size() == 8);
	CHECK(a.Last() == 8);
}

// ---------------------------------------------------------------- 추가

TEST(Array, AddGrows)
{
	Array<int> a;
	for (int i = 0; i < 1000; ++i)
	{
		a.Add(i);
	}
	REQUIRE(a.Size() == 1000);
	CHECK(a.Capacity() >= a.Size());
	bool allOk = true;
	for (int i = 0; i < 1000; ++i)
	{
		allOk = allOk && a[static_cast<unsigned>(i)] == i;
	}
	CHECK(allOk);
}

TEST(Array, AddNonTrivialNoLeak)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a;
	for (int i = 0; i < 100; ++i)
	{
		a.Emplace(i);
	}
	CHECK(a.Size() == 100);
	CHECK(a[99] == 99);
	CHECK(LifetimeCounter::alive == 100);
}

TEST(Array, AddOwnElementWhileFull)
{
	// 재할당이 일어나는 순간 a[0]은 옛 버퍼를 가리킨다.
	// 새 원소를 먼저 만들고 나서 옛 원소를 옮겨야 안전하다 (EmplaceSlow).
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 42 };
	REQUIRE(a.Size() == a.Capacity());
	a.Add(a[0]);
	REQUIRE(a.Size() == 2);
	CHECK(a[1] == 42);
}

// ---------------------------------------------------------------- 삽입

TEST(Array, InsertFrontMiddleEnd)
{
	Array<int> a = { 1, 3 };
	a.Insert(1, 2);   // 중간
	a.Insert(0, 0);   // 앞
	a.Insert(4, 4);   // 끝 (== Size)
	CHECK(a == Array<int>({ 0, 1, 2, 3, 4 }));
}

TEST(Array, InsertNonTrivialNoLeak)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a;
	for (int i = 0; i < 50; ++i)
	{
		a.Insert(0, LifetimeCounter(i));
	}
	REQUIRE(a.Size() == 50);
	CHECK(a.First() == 49);
	CHECK(a.Last() == 0);
}

TEST(Array, InsertOwnElement)
{
	// Insert(0, a[2]): 원소를 뒤로 미는 동안 a[2]의 내용이 바뀐다.
	// 값을 먼저 복사해 두지 않으면 엉뚱한 값이 들어간다.
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 10, 20, 30 };
	REQUIRE(a.Size() == a.Capacity());   // 재할당까지 겹치는 경우
	a.Insert(0, a[2]);
	CHECK(a == Array<LifetimeCounter>({ 30, 10, 20, 30 }));

	a.Reserve(16);                       // 재할당 없이 미는 경우
	a.Insert(1, a[3]);
	CHECK(a == Array<LifetimeCounter>({ 30, 30, 10, 20, 30 }));
}

// ---------------------------------------------------------------- 제거

TEST(Array, RemoveAtKeepsOrder)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 0, 1, 2, 3, 4 };
	a.RemoveAt(1);
	CHECK(a == Array<LifetimeCounter>({ 0, 2, 3, 4 }));
	a.RemoveAt(3);
	CHECK(a == Array<LifetimeCounter>({ 0, 2, 3 }));
	CHECK(LifetimeCounter::alive == 3);   // 비교용 임시 Array들은 이미 파괴됨
}

TEST(Array, RemoveAtSwap)
{
	Array<int> a = { 0, 1, 2, 3 };
	a.RemoveAtSwap(0);                // 마지막 원소가 0번 자리로
	CHECK(a == Array<int>({ 3, 1, 2 }));
	a.RemoveAtSwap(2);                // 마지막 원소 제거
	CHECK(a == Array<int>({ 3, 1 }));
}

TEST(Array, Pop)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2 };
	a.Pop();
	CHECK(a.Size() == 1);
	CHECK(LifetimeCounter::alive == 1);
}

TEST(Array, ClearKeepsCapacity)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3 };
	const auto capacity = a.Capacity();
	a.Clear();
	CHECK(a.IsEmpty());
	CHECK(a.Capacity() == capacity);
	CHECK(LifetimeCounter::alive == 0);
}

// ---------------------------------------------------------------- 크기 / 용량

TEST(Array, ReserveDoesNotChangeSize)
{
	Array<int> a = { 1, 2 };
	a.Reserve(100);
	CHECK(a.Size() == 2);
	CHECK(a.Capacity() >= 100);
	CHECK(a[1] == 2);
}

TEST(Array, ResizeGrowAndShrink)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2 };
	a.Resize(5);
	REQUIRE(a.Size() == 5);
	CHECK(a[1] == 2);
	CHECK(a[4] == 0);                 // 기본 생성
	a.Resize(1);
	CHECK(a.Size() == 1);
	CHECK(LifetimeCounter::alive == 1);
}

TEST(Array, ResizeWithValue)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1 };
	a.Resize(4, LifetimeCounter(7));
	CHECK(a == Array<LifetimeCounter>({ 1, 7, 7, 7 }));
	a.Resize(2, LifetimeCounter(9));  // 줄어들 때는 값이 안 쓰임
	CHECK(a == Array<LifetimeCounter>({ 1, 7 }));
}

TEST(Array, ResizeWithOwnElement)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 5 };
	a.Resize(10, a[0]);               // 재할당 중 a[0]이 옛 버퍼에 있음
	REQUIRE(a.Size() == 10);
	CHECK(a[9] == 5);
}

TEST(Array, Shrink)
{
	Array<int> a;
	a.Reserve(100);
	a.Add(1);
	a.Shrink();
	CHECK(a.Capacity() == 1);
	CHECK(a[0] == 1);

	a.Clear();
	a.Shrink();
	CHECK(a.Capacity() == 0);
}

// ---------------------------------------------------------------- 검색 / 비교

TEST(Array, FindAndContains)
{
	Array<int> a = { 5, 6, 7, 6 };
	CHECK(a.Find(6) == 1);            // 처음 나온 위치
	CHECK(a.Find(9) == Array<int>::InvalidIndex);
	CHECK(a.Contains(7));
	CHECK(!a.Contains(0));

	Array<int> empty;
	CHECK(empty.Find(0) == Array<int>::InvalidIndex);
}

TEST(Array, Equality)
{
	CHECK(Array<int>({ 1, 2 }) == Array<int>({ 1, 2 }));
	CHECK(!(Array<int>({ 1, 2 }) == Array<int>({ 1, 3 })));
	CHECK(!(Array<int>({ 1, 2 }) == Array<int>({ 1, 2, 3 })));
	CHECK(Array<int>() == Array<int>());
}

TEST(Array, Swap)
{
	Array<int> a = { 1, 2, 3 };
	Array<int> b = { 9 };
	a.Swap(b);
	CHECK(a == Array<int>({ 9 }));
	CHECK(b == Array<int>({ 1, 2, 3 }));
}

// ---------------------------------------------------------------- 반복자

TEST(Array, RangeFor)
{
	Array<int> a = { 1, 2, 3, 4 };
	int sum = 0;
	for (int x : a)
	{
		sum += x;
	}
	CHECK(sum == 10);

	for (int& x : a)
	{
		x *= 2;
	}
	CHECK(a == Array<int>({ 2, 4, 6, 8 }));

	const Array<int>& ca = a;
	int constSum = 0;
	for (const int& x : ca)
	{
		constSum += x;
	}
	CHECK(constSum == 20);
}

TEST(Array, WorksWithStdAlgorithms)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 5, 3, 9, 1, 7 };
	std::sort(a.begin(), a.end());
	CHECK(a == Array<LifetimeCounter>({ 1, 3, 5, 7, 9 }));

	auto it = std::find(a.begin(), a.end(), LifetimeCounter(7));
	CHECK(it != a.end());
	CHECK(it - a.begin() == 3);
}

// ---------------------------------------------------------------- Resize 추가 검사

TEST(Array, ResizeZeroesReusedMemory)
{
	// Clear 뒤에도 버퍼에는 옛 값이 남아 있다. Resize(n)은 그 값을 0으로 덮어야 한다.
	Array<int> a(100, 7);
	a.Clear();
	a.Resize(100);
	bool allZero = true;
	for (int x : a)
	{
		allZero = allZero && x == 0;
	}
	CHECK(a.Size() == 100);
	CHECK(allZero);
}

TEST(Array, ResizeOnlyTouchesNewElements)
{
	LifetimeScope scope;
	Array<LifetimeCounter> a = { 1, 2, 3 };
	a.Reserve(10);
	const LifetimeCounter* oldData = a.Data();
	LifetimeCounter::ResetCounters();
	LifetimeCounter::alive = 3;

	a.Resize(3);                      // 같은 크기: 아무 일도 없어야 함
	CHECK(LifetimeCounter::constructed == 0 && LifetimeCounter::destroyed == 0);

	a.Resize(5);                      // 용량 안에서 늘리기: 2개만 생성
	CHECK(a.Data() == oldData);
	CHECK(LifetimeCounter::constructed == 2 && LifetimeCounter::moved == 0);

	a.Resize(7, a[1]);                // 자기 원소로 채우기: 2개만 복사 생성
	CHECK(a.Data() == oldData);
	CHECK(LifetimeCounter::copied == 2);
	CHECK(a[5] == 2 && a[6] == 2);

	a.Resize(0);
	CHECK(a.IsEmpty());
	CHECK(a.Capacity() == 10);
	CHECK(LifetimeCounter::destroyed == 7);
}

TEST(Array, ResizeEmptyToZero)
{
	Array<int> a;
	a.Resize(0);
	a.Resize(0, 5);
	CHECK(a.IsEmpty());
	CHECK(a.Data() == nullptr);
}
