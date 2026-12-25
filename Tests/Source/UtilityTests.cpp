// Tests/Source/UtilityTests.cpp
#include <type_traits>
#include <utility>

#include "DreamTL/Algorithm.h"
#include "DreamTL/Array.h"
#include "DreamTL/String.h"
#include "DreamTL/ToString.h"
#include "DreamTL/UniquePtr.h"
#include "DreamTL/Utility.h"
#include "TestFramework.h"

using DreamTL::RemoveReference;

namespace
{
	static_assert(std::is_same_v<RemoveReference<int>, int>);
	static_assert(std::is_same_v<RemoveReference<int&>, int>);
	static_assert(std::is_same_v<RemoveReference<int&&>, int>);
	static_assert(std::is_same_v<RemoveReference<const int&>, const int>);
	static_assert(std::is_same_v<RemoveReference<int(&)[3]>, int[3]>);

	// std와 같은 타입을 돌려준다
	template<typename T>
	constexpr bool IsSameAsStd =
		std::is_same_v<decltype(DreamTL::Move(std::declval<T>())), decltype(std::move(std::declval<T>()))> &&
		std::is_same_v<decltype(DreamTL::Forward<T>(std::declval<T>())), decltype(std::forward<T>(std::declval<T>()))> &&
		std::is_same_v<decltype(DreamTL::Forward<T>(std::declval<RemoveReference<T>&>())), decltype(std::forward<T>(std::declval<RemoveReference<T>&>()))>;
	static_assert(IsSameAsStd<int>);
	static_assert(IsSameAsStd<int&>);
	static_assert(IsSameAsStd<int&&>);
	static_assert(IsSameAsStd<const int&>);
	static_assert(IsSameAsStd<const int&&>);

	// 임시 값을 T&로 바꾸면 사라진 값을 가리키게 되므로 컴파일되지 않아야 한다
	template<typename T, typename Arg>
	concept CanForward = requires(Arg&& _arg) { DreamTL::Forward<T>(static_cast<Arg&&>(_arg)); };
	static_assert(CanForward<int&, int&>);
	static_assert(CanForward<int, int>);
	static_assert(!CanForward<int&, int>);

	constexpr int MoveInt(int _value) { return DreamTL::Move(_value); }
	static_assert(MoveInt(3) == 3);

	constexpr bool SwapsAtCompileTime()
	{
		int a = 1;
		int b = 2;
		DreamTL::Swap(a, b);
		return a == 2 && b == 1;
	}
	static_assert(SwapsAtCompileTime());

	// 이동하다 예외를 던질 수 있는 타입이면 Swap도 그렇다고 알린다
	struct ThrowingMove
	{
		ThrowingMove(ThrowingMove&&) {}
		ThrowingMove& operator=(ThrowingMove&&) { return *this; }
	};
	static_assert(noexcept(DreamTL::Swap(std::declval<DreamTL::String&>(), std::declval<DreamTL::String&>())));
	static_assert(!noexcept(DreamTL::Swap(std::declval<ThrowingMove&>(), std::declval<ThrowingMove&>())));

	enum class Received { Copy, Move };
	Received Receive(const DreamTL::String&) { return Received::Copy; }
	Received Receive(DreamTL::String&&) { return Received::Move; }

	template<typename T>
	Received Pass(T&& _value) { return Receive(DreamTL::Forward<T>(_value)); }
}

// 게임 코드에 흔히 있을 법한 이름의 함수. DreamTL이 이 함수를 부르면 안 된다
namespace Game
{
	int moveCallCount = 0;
	struct Enemy { DreamTL::String name; };
	void Move(Enemy&) { ++moveCallCount; }
	template<typename T> void Forward(T&) { ++moveCallCount; }

	int swapCallCount = 0;
	void Swap(Enemy&, Enemy&) { ++swapCallCount; }
	void swap(Enemy&, Enemy&) { ++swapCallCount; }
}

TEST(Utility, MoveDoesNothingByItself)
{
	DreamTL::String text = "a string long enough to live on the heap";
	DreamTL::String&& reference = DreamTL::Move(text);
	CHECK(&reference == &text);
	CHECK(text == "a string long enough to live on the heap");

	const DreamTL::String moved = DreamTL::Move(text);
	CHECK(moved == "a string long enough to live on the heap");
	CHECK(text.IsEmpty());
}

TEST(Utility, ForwardKeepsWhatWasGiven)
{
	DreamTL::String text = "text";
	const DreamTL::String constText = "text";
	CHECK(Pass(text) == Received::Copy);
	CHECK(Pass(constText) == Received::Copy);
	CHECK(Pass(DreamTL::Move(text)) == Received::Move);
	CHECK(Pass(DreamTL::String("text")) == Received::Move);
	// const는 가져갈 수 없으므로 Move해도 복사된다
	CHECK(Pass(DreamTL::Move(constText)) == Received::Copy);
}

TEST(Utility, UserFunctionNamedMoveIsNotCalled)
{
	DreamTL::Array<Game::Enemy> enemies;
	for (int i = 0; i < 20; ++i) enemies.Add(Game::Enemy{ "enemy" });
	enemies.Insert(0, Game::Enemy{ "boss" });
	enemies.RemoveAt(1);
	enemies.Emplace(Game::Enemy{ "last" });

	CHECK(enemies.Size() == 21);
	CHECK(enemies[0].name == "boss");
	CHECK(enemies[20].name == "last");
	CHECK(Game::moveCallCount == 0);
}

TEST(Utility, Swap)
{
	DreamTL::String a = "a string long enough to live on the heap";
	DreamTL::String b = "short";
	const char* address = a.CStr();
	DreamTL::Swap(a, b);
	CHECK(a == "short");
	CHECK(b == "a string long enough to live on the heap");
	CHECK(b.CStr() == address);   // 글자를 복사하지 않고 메모리의 주인만 바뀐다

	DreamTL::Swap(b, b);
	CHECK(b == "a string long enough to live on the heap");
}

TEST(Utility, SwapMoveOnly)
{
	DreamTL::UniquePtr<int> a = DreamTL::MakeUnique<int>(1);
	DreamTL::UniquePtr<int> b;
	DreamTL::Swap(a, b);
	CHECK(!a);
	CHECK(*b == 1);
}

TEST(Utility, UserFunctionNamedSwapIsNotCalled)
{
	DreamTL::Array<Game::Enemy> enemies;
	for (int i = 0; i < 100; ++i) enemies.Add(Game::Enemy{ DreamTL::ToString((i * 37) % 100 + 100) });
	DreamTL::Sort(enemies.begin(), enemies.end(), [](const Game::Enemy& _a, const Game::Enemy& _b) { return _a.name < _b.name; });

	bool isSorted = true;
	for (unsigned i = 0; i < 100; ++i) isSorted &= enemies[i].name == DreamTL::ToString(i + 100);
	CHECK(isSorted);
	CHECK(Game::swapCallCount == 0);
}
