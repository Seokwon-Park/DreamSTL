// Tests/Source/UtilityTests.cpp
#include <type_traits>
#include <utility>

#include "DreamSTL/Array.h"
#include "DreamSTL/String.h"
#include "DreamSTL/Utility.h"
#include "TestFramework.h"

using DreamSTL::RemoveReference;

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
		std::is_same_v<decltype(DreamSTL::Move(std::declval<T>())), decltype(std::move(std::declval<T>()))> &&
		std::is_same_v<decltype(DreamSTL::Forward<T>(std::declval<T>())), decltype(std::forward<T>(std::declval<T>()))> &&
		std::is_same_v<decltype(DreamSTL::Forward<T>(std::declval<RemoveReference<T>&>())), decltype(std::forward<T>(std::declval<RemoveReference<T>&>()))>;
	static_assert(IsSameAsStd<int>);
	static_assert(IsSameAsStd<int&>);
	static_assert(IsSameAsStd<int&&>);
	static_assert(IsSameAsStd<const int&>);
	static_assert(IsSameAsStd<const int&&>);

	// 임시 값을 T&로 바꾸면 사라진 값을 가리키게 되므로 컴파일되지 않아야 한다
	template<typename T, typename Arg>
	concept CanForward = requires(Arg&& _arg) { DreamSTL::Forward<T>(static_cast<Arg&&>(_arg)); };
	static_assert(CanForward<int&, int&>);
	static_assert(CanForward<int, int>);
	static_assert(!CanForward<int&, int>);

	constexpr int MoveInt(int _value) { return DreamSTL::Move(_value); }
	static_assert(MoveInt(3) == 3);

	enum class Received { Copy, Move };
	Received Receive(const DreamSTL::String&) { return Received::Copy; }
	Received Receive(DreamSTL::String&&) { return Received::Move; }

	template<typename T>
	Received Pass(T&& _value) { return Receive(DreamSTL::Forward<T>(_value)); }
}

// 게임 코드에 흔히 있을 법한 이름의 함수. DreamSTL이 이 함수를 부르면 안 된다
namespace Game
{
	int moveCallCount = 0;
	struct Enemy { DreamSTL::String name; };
	void Move(Enemy&) { ++moveCallCount; }
	template<typename T> void Forward(T&) { ++moveCallCount; }
}

TEST(Utility, MoveDoesNothingByItself)
{
	DreamSTL::String text = "a string long enough to live on the heap";
	DreamSTL::String&& reference = DreamSTL::Move(text);
	CHECK(&reference == &text);
	CHECK(text == "a string long enough to live on the heap");

	const DreamSTL::String moved = DreamSTL::Move(text);
	CHECK(moved == "a string long enough to live on the heap");
	CHECK(text.IsEmpty());
}

TEST(Utility, ForwardKeepsWhatWasGiven)
{
	DreamSTL::String text = "text";
	const DreamSTL::String constText = "text";
	CHECK(Pass(text) == Received::Copy);
	CHECK(Pass(constText) == Received::Copy);
	CHECK(Pass(DreamSTL::Move(text)) == Received::Move);
	CHECK(Pass(DreamSTL::String("text")) == Received::Move);
	// const는 가져갈 수 없으므로 Move해도 복사된다
	CHECK(Pass(DreamSTL::Move(constText)) == Received::Copy);
}

TEST(Utility, UserFunctionNamedMoveIsNotCalled)
{
	DreamSTL::Array<Game::Enemy> enemies;
	for (int i = 0; i < 20; ++i) enemies.Add(Game::Enemy{ "enemy" });
	enemies.Insert(0, Game::Enemy{ "boss" });
	enemies.RemoveAt(1);
	enemies.Emplace(Game::Enemy{ "last" });

	CHECK(enemies.Size() == 21);
	CHECK(enemies[0].name == "boss");
	CHECK(enemies[20].name == "last");
	CHECK(Game::moveCallCount == 0);
}
