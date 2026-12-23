// Tests/Source/FunctionTests.cpp
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "DreamSTL/Array.h"
#include "DreamSTL/Function.h"
#include "DreamSTL/Queue.h"
#include "DreamSTL/UniquePtr.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::Function;
using DreamSTL::UniqueFunction;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	int Double(int _value) { return _value * 2; }

	struct Calculator
	{
		int base = 10;
		int Add(int _value) const { return base + _value; }
	};

	// 자기 주소를 돌려준다. 객체 안에 담겼는지, 힙에 담겼는지 알 수 있다
	template<std::size_t Size>
	struct AddressOf
	{
		unsigned char bytes[Size] = {};
		const void* operator()() const { return this; }
	};

	struct alignas(16) Aligned16
	{
		unsigned char bytes[16] = {};
		const void* operator()() const { return this; }
	};

	struct ThrowingMove
	{
		ThrowingMove() = default;
		ThrowingMove(const ThrowingMove&) {}
		const void* operator()() const { return this; }
	};

	template<typename FunctionType>
	bool IsInside(const FunctionType& _function)
	{
		const auto target = reinterpret_cast<std::uintptr_t>(_function());
		const auto begin = reinterpret_cast<std::uintptr_t>(&_function);
		return target >= begin && target < begin + sizeof(_function);
	}
}

// ---------------------------------------------------------------- 컴파일 시간 검사

static_assert(sizeof(Function<void()>) == 64 && sizeof(UniqueFunction<void()>) == 64);

static_assert(std::is_copy_constructible_v<Function<void()>> && std::is_copy_assignable_v<Function<void()>>);
static_assert(!std::is_copy_constructible_v<UniqueFunction<void()>> && !std::is_copy_assignable_v<UniqueFunction<void()>>);
static_assert(std::is_nothrow_move_constructible_v<Function<void()>> && std::is_nothrow_move_assignable_v<Function<void()>>);
static_assert(std::is_nothrow_move_constructible_v<UniqueFunction<void()>> && std::is_nothrow_move_assignable_v<UniqueFunction<void()>>);

// 부르는 방법이 맞지 않으면 담을 수 없다
static_assert(std::is_constructible_v<Function<int(int)>, int(*)(int)>);
static_assert(!std::is_constructible_v<Function<int(int)>, int(*)(const char*)>);
static_assert(!std::is_constructible_v<Function<int(int)>, std::string(*)(int)>);
static_assert(!std::is_constructible_v<Function<int(int)>, int>);
static_assert(std::is_constructible_v<Function<void(int)>, int(*)(int)>);            // 반환값은 버릴 수 있다

static_assert(std::is_convertible_v<Function<void()>, UniqueFunction<void()>>);

// ---------------------------------------------------------------- 둘의 공통 동작

template<typename Void, typename Int>
static void CheckCommon()
{
	Void empty;
	CHECK(!empty.IsValid() && !empty);
	empty.Reset();
	Void null = nullptr;
	CHECK(!null);

	int calls = 0;
	Void f = [&calls] { ++calls; };
	CHECK(f.IsValid() && f);
	f();
	f();
	CHECK(calls == 2);

	Void moved = std::move(f);
	CHECK(!f && moved);
	moved();
	CHECK(calls == 3);

	f = std::move(moved);                   // 빈 곳으로 이동
	CHECK(f && !moved);
	Void& self = f;
	f = std::move(self);
	CHECK(f);
	f = [&calls] { calls += 10; };          // 다른 람다로 교체
	f();
	CHECK(calls == 13);
	f = nullptr;
	CHECK(!f);

	Int function = Double;                  // 함수
	CHECK(function(21) == 42);
	function = &Double;
	CHECK(function(4) == 8);
	int (*nullPointer)(int) = nullptr;
	function = nullPointer;                 // nullptr인 함수 포인터는 비어 있는 것으로 본다
	CHECK(!function);

	const Int counter = [count = 0](int _step) mutable { return count += _step; };
	CHECK(counter(2) == 2 && counter(3) == 5);   // 상태가 유지된다

	Int a = [](int _value) { return _value + 1; };
	Int b;
	a.Swap(b);
	CHECK(!a && b && b(1) == 2);
	a = [text = std::string(100, 'x')](int _value) { return static_cast<int>(text.size()) + _value; };
	a.Swap(b);
	CHECK(a(1) == 2 && b(1) == 101);
}

TEST(Function, Common) { CheckCommon<Function<void()>, Function<int(int)>>(); }
TEST(UniqueFunction, Common) { CheckCommon<UniqueFunction<void()>, UniqueFunction<int(int)>>(); }

// ---------------------------------------------------------------- 인자와 반환값

TEST(Function, Arguments)
{
	Function<void(int&)> byReference = [](int& _value) { _value = 7; };
	int value = 0;
	byReference(value);
	CHECK(value == 7);

	Function<int(std::unique_ptr<int>)> moveOnly = [](std::unique_ptr<int> _ptr) { return *_ptr; };
	CHECK(moveOnly(std::make_unique<int>(5)) == 5);

	Function<int&()> returnsReference = [&value]() -> int& { return value; };
	returnsReference() = 9;
	CHECK(value == 9);

	Function<std::unique_ptr<int>()> returnsMoveOnly = [] { return std::make_unique<int>(3); };
	CHECK(*returnsMoveOnly() == 3);

	Function<int(const Calculator&, int)> member = &Calculator::Add;
	CHECK(member(Calculator{}, 5) == 15);
	Function<int(const Calculator&)> memberVariable = &Calculator::base;
	CHECK(memberVariable(Calculator{}) == 10);
}

TEST(Function, ArgumentIsNotCopied)
{
	LifetimeScope scope;
	Function<int(LifetimeCounter)> f = [](LifetimeCounter _value) { return _value.value; };
	CHECK(f(LifetimeCounter(5)) == 5);
	CHECK(LifetimeCounter::copied == 0);
}

// ---------------------------------------------------------------- 저장 위치

template<template<typename> typename FunctionType>
static void CheckStorage()
{
	using Address = FunctionType<const void*()>;

	CHECK(IsInside(Address(AddressOf<1>())));
	CHECK(IsInside(Address(AddressOf<56>())));
	CHECK(!IsInside(Address(AddressOf<57>())));
	CHECK(!IsInside(Address(Aligned16())));      // 정렬을 맞출 수 없다
	CHECK(!IsInside(Address(ThrowingMove())));

	Address aligned = Aligned16();
	CHECK(reinterpret_cast<std::uintptr_t>(aligned()) % 16 == 0);

	Address heap = AddressOf<100>();
	const void* address = heap();
	Address moved = std::move(heap);
	CHECK(moved() == address);                   // 힙에 있으면 주소만 넘긴다
}

TEST(Function, Storage) { CheckStorage<Function>(); }
TEST(UniqueFunction, Storage) { CheckStorage<UniqueFunction>(); }

// ---------------------------------------------------------------- 수명

// Padding으로 객체 안과 힙을 나눈다
template<template<typename> typename FunctionType, std::size_t Padding>
static void CheckLifetime()
{
	LifetimeScope scope;
	struct Pad { unsigned char bytes[Padding] = {}; };

	FunctionType<int()> f = [counter = LifetimeCounter(5), pad = Pad{}] { return counter.value + pad.bytes[0]; };
	CHECK(LifetimeCounter::alive == 1);
	CHECK(LifetimeCounter::copied == 0);

	FunctionType<int()> g = std::move(f);
	CHECK(LifetimeCounter::alive == 1 && g() == 5);

	g = [counter = LifetimeCounter(6), pad = Pad{}] { return counter.value + pad.bytes[0]; };
	CHECK(LifetimeCounter::alive == 1 && g() == 6);

	f = std::move(g);
	f.Swap(g);
	CHECK(LifetimeCounter::alive == 1 && g() == 6);
	CHECK(LifetimeCounter::copied == 0);
	g.Reset();
	CHECK(LifetimeCounter::alive == 0 && !g);

	DreamSTL::Array<FunctionType<int()>> array;   // 재할당되며 여러 번 옮겨진다
	for (int i = 0; i < 100; ++i)
		array.Add([counter = LifetimeCounter(i), pad = Pad{}] { return counter.value + pad.bytes[0]; });
	array.RemoveAt(0);
	bool same = true;
	for (int i = 0; i < 99; ++i)
		same = same && array[i]() == i + 1;
	CHECK(same);
	CHECK(LifetimeCounter::alive == 99);
}

TEST(Function, Lifetime)
{
	CheckLifetime<Function, 1>();
	CheckLifetime<Function, 100>();
}

TEST(UniqueFunction, Lifetime)
{
	CheckLifetime<UniqueFunction, 1>();
	CheckLifetime<UniqueFunction, 100>();
}

template<std::size_t Padding>
static void CheckCopy()
{
	LifetimeScope scope;
	struct Pad { unsigned char bytes[Padding] = {}; };

	Function<int()> f = [counter = LifetimeCounter(0), pad = Pad{}]() mutable { return ++counter.value + pad.bytes[0]; };
	f();
	Function<int()> copy = f;
	CHECK(LifetimeCounter::alive == 2);
	CHECK(f() == 2 && f() == 3);
	CHECK(copy() == 2);                     // 복사한 뒤로는 서로 영향을 주지 않는다

	copy = f;
	CHECK(LifetimeCounter::alive == 2 && copy() == 4);
	Function<int()>& self = copy;
	copy = self;
	CHECK(LifetimeCounter::alive == 2 && copy() == 5);
	copy = Function<int()>();
	CHECK(LifetimeCounter::alive == 1 && !copy);
	const Function<int()> empty;
	f = empty;
	CHECK(LifetimeCounter::alive == 0 && !f);
}

TEST(Function, Copy)
{
	CheckCopy<1>();
	CheckCopy<100>();
}

// 담긴 것 안에 있던 함수로 바꾸는 경우. 옮기기 전에 지우면 이미 사라진 것을 읽는다
TEST(Function, AssignFromInsideTarget)
{
	LifetimeScope scope;
	struct Node { Function<int()> next; LifetimeCounter counter; };
	auto node = std::make_shared<Node>();
	node->next = [counter = LifetimeCounter(8)] { return counter.value; };
	Node* inside = node.get();

	Function<int()> f = [node = std::move(node)] { return node->counter.value; };
	f = std::move(inside->next);
	CHECK(f() == 8);
	CHECK(LifetimeCounter::alive == 1);
}

// ---------------------------------------------------------------- UniqueFunction

TEST(UniqueFunction, MoveOnlyTarget)
{
	LifetimeScope scope;
	auto counter = DreamSTL::MakeUnique<LifetimeCounter>(3);
	UniqueFunction<int()> f = [counter = std::move(counter)] { return counter->value; };
	CHECK(f() == 3);

	DreamSTL::Queue<UniqueFunction<int()>> queue;   // 렌더 명령처럼 넣고 꺼내 부른다
	queue.Enqueue(std::move(f));
	auto command = queue.Dequeue();
	CHECK(command() == 3 && LifetimeCounter::alive == 1);
}

TEST(UniqueFunction, FromFunction)
{
	LifetimeScope scope;
	Function<const void*()> address = AddressOf<56>();
	UniqueFunction<const void*()> converted = std::move(address);
	CHECK(IsInside(converted));             // 다시 감쌌다면 64바이트라 힙으로 갔을 것이다
	CHECK(!address);

	const Function<int()> f = [counter = LifetimeCounter(4)] { return counter.value; };
	UniqueFunction<int()> copied = f;
	CHECK(f() == 4 && copied() == 4 && LifetimeCounter::alive == 2);

	UniqueFunction<int()> fromEmpty = Function<int()>();
	CHECK(!fromEmpty);

	Function<int(int)> otherEmpty;          // 모양이 다르면 감싸지만, 비어 있으면 그대로 비어 있다
	Function<long long(int)> wrapped = otherEmpty;
	CHECK(!wrapped);
	otherEmpty = Double;
	wrapped = otherEmpty;
	CHECK(wrapped(4) == 8);
}
