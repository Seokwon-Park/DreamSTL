// Tests/Source/AlgorithmTests.cpp
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "DreamSTL/Algorithm.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	// 길이 0~150, 시작 위치 0~3의 모든 조합에서 모든 위치를 찾아본다.
	// 블록 경계(15/16/17, 63/64/65)와 나머지 구간이 전부 포함된다.
	// 범위 바로 바깥에는 찾는 값을 놓아서, 범위를 벗어나 읽고 찾으면 실패하게 한다.
	template<typename T>
	bool CheckEveryPosition(T _filler, T _target)
	{
		for (int offset = 0; offset < 4; ++offset)
		{
			for (int length = 0; length <= 150; ++length)
			{
				std::vector<T> buffer(static_cast<std::size_t>(offset + length + 1), _filler);
				buffer[static_cast<std::size_t>(offset + length)] = _target;
				if (offset > 0) buffer[static_cast<std::size_t>(offset - 1)] = _target;

				T* first = buffer.data() + offset;
				const T* last = first + length;

				if (DreamSTL::Find<T>(first, last, _target) != last) return false;

				// 뒤에서부터 채우므로 매번 "여러 개 중 첫 번째"를 찾아야 한다.
				for (int i = length - 1; i >= 0; --i)
				{
					first[i] = _target;
					if (DreamSTL::Find<T>(first, last, _target) != first + i) return false;
				}
			}
		}
		return true;
	}
}

TEST(Find, EveryPositionBySize)
{
	CHECK(CheckEveryPosition<std::int8_t>(1, -7));
	CHECK(CheckEveryPosition<std::uint16_t>(1, 65535));
	CHECK(CheckEveryPosition<int>(1, -7));
	CHECK(CheckEveryPosition<std::int64_t>(1, -7));
}

TEST(Find, Int64HalfMatchIsNotEqual)
{
	// 위 4바이트만, 또는 아래 4바이트만 같은 값을 찾았다고 하면 안 된다.
	const std::int64_t target = 0x0000000100000002;
	CHECK(CheckEveryPosition<std::int64_t>(0x0000000100000009, target));
	CHECK(CheckEveryPosition<std::int64_t>(0x0000000900000002, target));
}

TEST(Find, Pointers)
{
	int a = 0, b = 0;
	CHECK(CheckEveryPosition<int*>(&a, &b));
	CHECK(CheckEveryPosition<int*>(&a, nullptr));
}

TEST(Find, FloatUsesOperatorEqual)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float values[] = { 1.0f, nan, -0.0f, 2.0f, 3.0f };
	CHECK(DreamSTL::Find(values, values + 5, 0.0f) == values + 2);   // -0.0 == 0.0
	CHECK(DreamSTL::Find(values, values + 5, nan) == values + 5);    // NaN != NaN
}

TEST(Find, NonTrivialType)
{
	const std::string values[] = { "a", "b", "c", "b" };
	CHECK(DreamSTL::Find(values, values + 4, std::string("b")) == values + 1);
	CHECK(DreamSTL::Find(values, values + 4, std::string("z")) == values + 4);
}

TEST(Find, EmptyRange)
{
	const int* null = nullptr;
	CHECK(DreamSTL::Find(null, null, 1) == null);
}

// ---------------------------------------------------------------- MoveBackward

TEST(MoveBackward, OverlappingTrivial)
{
	int values[] = { 1, 2, 3, 4, 0 };
	int* result = DreamSTL::MoveBackward(values, values + 4, values + 5);
	CHECK(result == values + 1);
	CHECK(values[1] == 1 && values[2] == 2 && values[3] == 3 && values[4] == 4);
}

TEST(MoveBackward, OverlappingNonTrivial)
{
	LifetimeScope scope;
	LifetimeCounter values[] = { 1, 2, 3, 4, 0 };
	const int constructed = LifetimeCounter::constructed + LifetimeCounter::copied + LifetimeCounter::moved;

	LifetimeCounter* result = DreamSTL::MoveBackward(values, values + 4, values + 5);
	CHECK(result == values + 1);
	CHECK(values[0] == LifetimeCounter::MovedFromValue);
	CHECK(values[1] == 1 && values[2] == 2 && values[3] == 3 && values[4] == 4);

	// 대입만 해야 한다. 생성도, 복사도, 파괴도 없어야 한다.
	CHECK(LifetimeCounter::moveAssigned == 4);
	CHECK(LifetimeCounter::copyAssigned == 0);
	CHECK(LifetimeCounter::constructed + LifetimeCounter::copied + LifetimeCounter::moved == constructed);
	CHECK(LifetimeCounter::destroyed == 0);
}

TEST(MoveBackward, EmptyRange)
{
	int values[] = { 1, 2 };
	CHECK(DreamSTL::MoveBackward(values, values, values + 2) == values + 2);
	CHECK(values[0] == 1 && values[1] == 2);
}

// ---------------------------------------------------------------- MoveForward

TEST(MoveForward, OverlappingTrivial)
{
	int values[] = { 0, 1, 2, 3, 4 };
	int* result = DreamSTL::MoveForward(values + 1, values + 5, values);
	CHECK(result == values + 4);
	CHECK(values[0] == 1 && values[1] == 2 && values[2] == 3 && values[3] == 4);
}

TEST(MoveForward, OverlappingNonTrivial)
{
	LifetimeScope scope;
	LifetimeCounter values[] = { 0, 1, 2, 3, 4 };
	const int constructed = LifetimeCounter::constructed + LifetimeCounter::copied + LifetimeCounter::moved;

	LifetimeCounter* result = DreamSTL::MoveForward(values + 1, values + 5, values);
	CHECK(result == values + 4);
	CHECK(values[0] == 1 && values[1] == 2 && values[2] == 3 && values[3] == 4);
	CHECK(values[4] == LifetimeCounter::MovedFromValue);

	CHECK(LifetimeCounter::moveAssigned == 4);
	CHECK(LifetimeCounter::copyAssigned == 0);
	CHECK(LifetimeCounter::constructed + LifetimeCounter::copied + LifetimeCounter::moved == constructed);
	CHECK(LifetimeCounter::destroyed == 0);
}

TEST(MoveForward, EmptyRange)
{
	int values[] = { 1, 2 };
	CHECK(DreamSTL::MoveForward(values + 2, values + 2, values) == values);
	CHECK(values[0] == 1 && values[1] == 2);
}

// ---------------------------------------------------------------- Equal

TEST(Equal, DetectsDifferenceAtEveryPosition)
{
	// 마지막 원소 하나만 달라도 찾아야 한다. 바이트 수를 잘못 계산하면 뒤쪽을 놓친다.
	bool ok = true;
	for (int length = 0; length <= 40; ++length)
	{
		std::vector<int> a(static_cast<std::size_t>(length) + 1, 5);
		std::vector<int> b = a;
		b.back() = 9;                 // 범위 바로 바깥의 차이는 무시해야 한다
		ok = ok && DreamSTL::Equal(a.data(), a.data() + length, b.data());

		for (int i = 0; i < length; ++i)
		{
			b[static_cast<std::size_t>(i)] = 6;
			ok = ok && !DreamSTL::Equal(a.data(), a.data() + length, b.data());
			b[static_cast<std::size_t>(i)] = 5;
		}
	}
	CHECK(ok);
}

TEST(Equal, FloatUsesOperatorEqual)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float plusZero[] = { 0.0f };
	const float minusZero[] = { -0.0f };
	const float nans[] = { nan };
	CHECK(DreamSTL::Equal(plusZero, plusZero + 1, minusZero));   // 비트는 다르지만 같다
	CHECK(!DreamSTL::Equal(nans, nans + 1, nans));               // 비트는 같지만 다르다
}

TEST(Equal, StructIgnoresPadding)
{
	struct Padded
	{
		char c;                       // 뒤에 패딩 3바이트
		int i;
		bool operator==(const Padded& _other) const { return c == _other.c && i == _other.i; }
	};
	Padded a, b;
	std::memset(&a, 0x00, sizeof(a));
	std::memset(&b, 0xFF, sizeof(b));
	a.c = b.c = 'x';
	a.i = b.i = 7;
	CHECK(DreamSTL::Equal(&a, &a + 1, &b));
}

TEST(Equal, NonTrivialAndEmpty)
{
	const std::string a[] = { "a", "b" };
	const std::string b[] = { "a", "c" };
	CHECK(DreamSTL::Equal(a, a + 1, b));
	CHECK(!DreamSTL::Equal(a, a + 2, b));

	const int* null = nullptr;
	CHECK(DreamSTL::Equal(null, null, null));
}

namespace
{
	constexpr int Numbers[] = { 3, 1, 4, 1, 5, 9, 2, 6, 5, 9 };
	constexpr const int* NumbersEnd = Numbers + 10;

	static_assert(DreamSTL::FindIf(Numbers, NumbersEnd, [](int _value) { return _value > 4; }) == Numbers + 4);
	static_assert(DreamSTL::Count(Numbers, NumbersEnd, 9) == 2);
	static_assert(DreamSTL::MinElement(Numbers, NumbersEnd) == Numbers + 1);
	static_assert(DreamSTL::MaxElement(Numbers, NumbersEnd) == Numbers + 5);

	struct Item { int key; int order; };
}

TEST(FindIf, EveryPosition)
{
	int values[8] = {};
	for (int i = 0; i < 8; ++i)
	{
		values[i] = 1;
		int* found = DreamSTL::FindIf(values, values + 8, [](int _value) { return _value == 1; });
		CHECK(found == values + i);
		*found = 0;   // const가 아닌 구간에서 찾으면 바꿀 수 있다
	}
	CHECK(DreamSTL::FindIf(values, values + 8, [](int _value) { return _value == 1; }) == values + 8);
}

TEST(FindIf, StopsAtFirstMatch)
{
	int callCount = 0;
	const int* found = DreamSTL::FindIf(Numbers, NumbersEnd, [&](int _value) { ++callCount; return _value == 4; });
	CHECK(found == Numbers + 2);
	CHECK(callCount == 3);
}

TEST(AnyOfAllOf, Results)
{
	const auto isPositive = [](int _value) { return _value > 0; };
	const auto isNine = [](int _value) { return _value == 9; };
	const auto isTen = [](int _value) { return _value == 10; };
	CHECK(DreamSTL::AnyOf(Numbers, NumbersEnd, isNine));
	CHECK(!DreamSTL::AnyOf(Numbers, NumbersEnd, isTen));
	CHECK(DreamSTL::AllOf(Numbers, NumbersEnd, isPositive));
	CHECK(!DreamSTL::AllOf(Numbers, NumbersEnd, isNine));

	// 마지막 원소만 맞거나 어긋날 때
	CHECK(DreamSTL::AnyOf(Numbers + 6, NumbersEnd, isNine));
	CHECK(!DreamSTL::AllOf(Numbers + 6, NumbersEnd, [](int _value) { return _value < 9; }));
}

TEST(AnyOfAllOf, EmptyRange)
{
	const auto always = [](int) { return true; };
	const auto never = [](int) { return false; };
	const int* none = nullptr;
	CHECK(!DreamSTL::AnyOf(none, none, always));
	CHECK(DreamSTL::AllOf(none, none, never));
	CHECK(DreamSTL::FindIf(none, none, always) == none);
	CHECK(DreamSTL::Count(none, none, 1) == 0);
	CHECK(DreamSTL::MinElement(none, none) == none);
	CHECK(DreamSTL::MaxElement(none, none) == none);
}

TEST(MinMaxElement, FirstOfEqualsLikeStd)
{
	// 같은 값이 많은 배열을 여러 개 만들어 std와 같은 자리를 고르는지 본다
	unsigned state = 1;
	bool isSame = true;
	for (int size = 1; size < 40; ++size)
	{
		Item items[40];
		for (int i = 0; i < size; ++i)
		{
			state = state * 1664525u + 1013904223u;
			items[i] = { static_cast<int>(state >> 16) % 6, i };
		}
		const auto isLess = [](const Item& _a, const Item& _b) { return _a.key < _b.key; };
		isSame &= DreamSTL::MinElement(items, items + size, isLess) == std::min_element(items, items + size, isLess);
		isSame &= DreamSTL::MaxElement(items, items + size, isLess) == std::max_element(items, items + size, isLess);
	}
	CHECK(isSame);
}
