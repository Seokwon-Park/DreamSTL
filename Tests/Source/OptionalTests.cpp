// Tests/Source/OptionalTests.cpp
#include <type_traits>

#include "DreamSTL/Array.h"
#include "DreamSTL/Optional.h"
#include "DreamSTL/String.h"
#include "DreamSTL/UniquePtr.h"
#include "TestFramework.h"

using DreamSTL::Optional;
using DreamSTL::String;

namespace
{
	struct Point { float x = 0.0f; float y = 0.0f; };

	// 기본 생성자가 없고, 살아 있는 개수를 센다
	struct Counted
	{
		static inline int alive = 0;
		int number;

		explicit Counted(int _number) : number(_number) { ++alive; }
		Counted(const Counted& _other) : number(_other.number) { ++alive; }
		Counted(Counted&& _other) noexcept : number(_other.number) { _other.number = -1; ++alive; }
		Counted& operator=(const Counted&) = default;
		Counted& operator=(Counted&& _other) noexcept { number = _other.number; _other.number = -1; return *this; }
		~Counted() { --alive; }
	};

	struct ThrowsOnCreate
	{
		explicit ThrowsOnCreate(bool _throws) { if (_throws) throw 1; }
		ThrowsOnCreate(const ThrowsOnCreate&) {}
	};

	struct Pinned
	{
		explicit Pinned(int _number) : number(_number) {}
		Pinned(const Pinned&) = delete;
		Pinned& operator=(const Pinned&) = delete;
		int number;
	};

	// 단순한 타입을 담으면 Optional도 메모리 복사로 옮길 수 있다
	static_assert(std::is_trivially_copyable_v<Optional<int>>);
	static_assert(std::is_trivially_copyable_v<Optional<Point>>);
	static_assert(!std::is_trivially_copyable_v<Optional<String>>);
	static_assert(sizeof(Optional<float>) == 8);

	// 담은 타입이 못 하는 일은 Optional도 못 한다
	using Unique = DreamSTL::UniquePtr<int>;
	static_assert(!std::is_copy_constructible_v<Optional<Unique>> && !std::is_copy_assignable_v<Optional<Unique>>);
	static_assert(std::is_nothrow_move_constructible_v<Optional<Unique>> && std::is_nothrow_move_assignable_v<Optional<Unique>>);
	static_assert(!std::is_copy_constructible_v<Optional<Pinned>> && !std::is_move_constructible_v<Optional<Pinned>>);

	// if (optional)은 되지만 숫자로 바뀌지는 않는다
	static_assert(!std::is_convertible_v<Optional<int>, bool>);

	bool Has(const Optional<Counted>& _value, int _number) { return _value.HasValue() && _value->number == _number; }

	constexpr Optional<int> FindEven(int _value)
	{
		if (_value % 2 != 0) return {};
		return _value;
	}
	static_assert(!FindEven(3));
	static_assert(*FindEven(4) == 4);
	static_assert(FindEven(3).ValueOr(7) == 7);
}

TEST(Optional, EmptyDoesNotCreateValue)
{
	{
		Optional<Counted> value;
		CHECK(!value);
		CHECK(!value.HasValue());
		CHECK(Counted::alive == 0);

		CHECK(value.Emplace(3).number == 3);
		CHECK(value.HasValue());
		CHECK(Counted::alive == 1);

		value.Emplace(4);
		CHECK(value->number == 4);
		CHECK(Counted::alive == 1);   // 있던 값은 지워졌다

		value.Reset();
		value.Reset();
		CHECK(!value);
		CHECK(Counted::alive == 0);

		value = Counted(5);
	}
	CHECK(Counted::alive == 0);
}

TEST(Optional, CopyAndMove)
{
	{
		const Optional<Counted> none;
		const Optional<Counted> one = Counted(1);

		Optional<Counted> a = one;
		CHECK(Has(a, 1) && Has(one, 1));
		Optional<Counted> b = none;
		CHECK(!b);

		b = one;                       // 없음 <- 있음
		CHECK(Has(b, 1));
		b = Optional<Counted>(Counted(2));   // 있음 <- 있음
		CHECK(Has(b, 2));
		a = none;                      // 있음 <- 없음
		CHECK(!a);
		a = none;                      // 없음 <- 없음
		CHECK(!a);

		Optional<Counted> c = DreamSTL::Move(b);
		CHECK(Has(c, 2));
		CHECK(Has(b, -1));   // 옮긴 뒤에도 남은 값이 있다
		a = DreamSTL::Move(c);
		CHECK(Has(a, 2));

		const Optional<Counted>& self = a;
		a = self;
		CHECK(Has(a, 2));
		a = {};
		CHECK(!a);
	}
	CHECK(Counted::alive == 0);
}

TEST(Optional, Access)
{
	Optional<String> name = String("a string long enough to live on the heap");
	name->Append("!");
	CHECK(*name == "a string long enough to live on the heap!");

	const Optional<String>& constName = name;
	CHECK(constName->Size() == 41);

	const String taken = *DreamSTL::Move(name);
	CHECK(taken.Size() == 41);
	CHECK(name->IsEmpty());

	Optional<Point> point = Point{ 1.0f, 2.0f };
	point->x = 3.0f;
	CHECK((*point).x == 3.0f && point->y == 2.0f);
}

TEST(Optional, ValueOr)
{
	Optional<String> name;
	CHECK(name.ValueOr("nobody") == "nobody");
	name = String("player");
	CHECK(name.ValueOr("nobody") == "player");
	CHECK(*name == "player");
	CHECK(DreamSTL::Move(name).ValueOr("nobody") == "player");
	CHECK(name->IsEmpty());
}

TEST(Optional, FalseIsAlsoAValue)
{
	const Optional<bool> value = false;
	CHECK(value.HasValue());
	CHECK(!*value);
	const Optional<int*> pointer = nullptr;
	CHECK(pointer.HasValue());
}

TEST(Optional, MoveOnlyAndPinned)
{
	Optional<Unique> pointer = DreamSTL::MakeUnique<int>(3);
	Optional<Unique> other = DreamSTL::Move(pointer);
	CHECK(**other == 3);
	CHECK(pointer.HasValue() && *pointer == nullptr);
	const Unique taken = *DreamSTL::Move(other);
	CHECK(*taken == 3);

	Optional<Pinned> pinned;       // 복사도 이동도 안 되는 타입은 Emplace로 만든다
	CHECK(pinned.Emplace(7).number == 7);
}

TEST(Optional, StaysEmptyWhenCreationThrows)
{
	Optional<ThrowsOnCreate> value;
	value.Emplace(false);
	bool isThrown = false;
	try { value.Emplace(true); }
	catch (int) { isThrown = true; }
	CHECK(isThrown);
	CHECK(!value);
}

TEST(Optional, InArray)
{
	{
		DreamSTL::Array<Optional<Counted>> values;
		for (int i = 0; i < 50; ++i) values.Add(i % 3 == 0 ? Optional<Counted>() : Optional<Counted>(Counted(i)));
		values.RemoveAt(0);

		bool isSame = values.Size() == 49;
		for (int i = 1; i < 50; ++i)
		{
			const Optional<Counted>& value = values[static_cast<unsigned>(i - 1)];
			isSame &= i % 3 == 0 ? !value : value && value->number == i;
		}
		CHECK(isSame);
		CHECK(Counted::alive == 33);
	}
	CHECK(Counted::alive == 0);
}
