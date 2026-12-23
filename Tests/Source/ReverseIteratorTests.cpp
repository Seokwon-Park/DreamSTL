// ReverseIterator 단위 테스트. 이 파일은 UTF-8이므로 /utf-8 옵션으로 컴파일해야 한다

#include <algorithm>
#include <iterator>
#include <utility>

#include "DreamSTL/Array.h"
#include "DreamSTL/ContiguousIterator.h"
#include "DreamSTL/HashMap.h"
#include "DreamSTL/List.h"
#include "DreamSTL/ReverseIterator.h"
#include "DreamSTL/String.h"
#include "TestFramework.h"

using namespace DreamSTL;

namespace
{
	using PointerReverse = ReverseIterator<int*>;
	using ListReverse = List<int>::ReverseIterator;

	// 표준 알고리즘이 요구하는 조건
	static_assert(IsRandomAccessIterator<PointerReverse> && !IsContiguousIterator<PointerReverse>);
	static_assert(IsRandomAccessIterator<ReverseIterator<ContiguousIterator<int>>>);
	static_assert(IsBidirectionalIterator<ListReverse> && !IsRandomAccessIterator<ListReverse>);

	// 이름표가 없어도 std 알고리즘이 연산을 보고 종류를 알아낸다
	static_assert(std::random_access_iterator<PointerReverse> && !std::contiguous_iterator<PointerReverse>);
	static_assert(std::random_access_iterator<ReverseIterator<ContiguousIterator<int>>>);
	static_assert(std::bidirectional_iterator<ListReverse> && !std::random_access_iterator<ListReverse>);
	static_assert(std::is_same_v<std::iterator_traits<PointerReverse>::iterator_category, std::random_access_iterator_tag>);

	// 크기가 늘지 않는다
	static_assert(sizeof(PointerReverse) == sizeof(int*));

	// Iterator -> ConstIterator만 가능
	static_assert(std::is_convertible_v<PointerReverse, ReverseIterator<const int*>>);
	static_assert(!std::is_constructible_v<PointerReverse, ReverseIterator<const int*>>);
	static_assert(std::is_convertible_v<ListReverse, List<int>::ConstReverseIterator>);

	template<typename Range>
	concept CanReverse = requires(Range&& _range) { Reversed(std::forward<Range>(_range)); };
	static_assert(CanReverse<Array<int>&> && CanReverse<const Array<int>&>);
	static_assert(!CanReverse<Array<int>> && !CanReverse<const Array<int>>);

	// StringView처럼 컴파일 시간에도 쓸 수 있다
	static_assert(*StringView("abc").rbegin() == 'c');

	struct Point
	{
		int x;
	};
}

// 자기 자신을 담는 타입. 멤버를 선언하는 순간에는 Node가 아직 완성되지 않았다
struct Node
{
	int value = 0;
	Array<Node> array;
	List<Node> list;
	HashMap<String, Node> map;
};

TEST(ReverseIterator, IncompleteElement)
{
	Node root;
	for (int i = 1; i <= 3; ++i)
	{
		root.array.Add(Node{ i, {}, {}, {} });
		root.list.Add(Node{ i, {}, {}, {} });
		root.map.Add(i == 1 ? "a" : i == 2 ? "b" : "c", Node{ i, {}, {}, {} });
	}
	CHECK(root.array.rbegin()->value == 3 && root.list.rbegin()->value == 3);
	CHECK(root.map.Size() == 3 && root.map.Find("b")->GetValue().value == 2);

	int order = 0;
	for (const Node& node : Reversed(root.array)) order = order * 10 + node.value;
	CHECK(order == 321);
}

TEST(ReverseIterator, ArrayOrder)
{
	Array<int> array = { 1, 2, 3 };
	const int expected[] = { 3, 2, 1 };
	CHECK(std::equal(array.rbegin(), array.rend(), std::begin(expected), std::end(expected)));
	CHECK(std::equal(std::as_const(array).rbegin(), std::as_const(array).rend(), std::begin(expected), std::end(expected)));
	CHECK(array.rbegin().Base() == array.end());

	*array.rbegin() = 30;
	CHECK(array[2] == 30);

	const Array<int> empty;
	CHECK(empty.rbegin() == empty.rend());
}

TEST(ReverseIterator, Arithmetic)
{
	Array<int> array = { 10, 20, 30, 40 };
	auto it = array.rbegin();
	CHECK(it[0] == 40 && it[3] == 10);
	CHECK(*(it + 1) == 30 && *(2 + it) == 20 && *(array.rend() - 1) == 10);
	CHECK(array.rend() - it == 4 && it - array.rend() == -4);
	CHECK(it < array.rend() && array.rend() > it && it <= it);

	CHECK(*it++ == 40 && *it == 30);
	CHECK(*++it == 20);
	CHECK(*it-- == 20 && *it == 30);
	CHECK(*--it == 40);
	it += 3;
	CHECK(*it == 10);
	it -= 2;
	CHECK(*it == 30);

	// Iterator와 ConstIterator 사이
	CHECK(array.rbegin() == std::as_const(array).rbegin());
	CHECK(std::as_const(array).rend() - array.rbegin() == 4);
	CHECK(array.rbegin() < std::as_const(array).rend());
}

TEST(ReverseIterator, Arrow)
{
	Array<Point> array = { Point{ 1 }, Point{ 2 } };
	CHECK(array.rbegin()->x == 2);

	List<Point> list;
	list.Add(Point{ 3 });
	list.Add(Point{ 4 });
	list.rbegin()->x = 5;
	CHECK(list.Last().x == 5);
}

TEST(ReverseIterator, SortDescending)
{
	Array<int> array = { 3, 1, 4, 1, 5, 9, 2, 6 };
	std::sort(array.rbegin(), array.rend());
	CHECK(std::is_sorted(array.begin(), array.end(), std::greater<>()));

	// 뒤에서부터 찾아 앞에서부터 센 위치로 바꾸기
	const auto found = std::find(array.rbegin(), array.rend(), 1);
	CHECK(found.Base() - array.begin() - 1 == 7);
}

TEST(ReverseIterator, Reversed)
{
	Array<int> array = { 1, 2, 3 };
	for (int& value : Reversed(array))
		value *= 10;

	int order = 0;
	for (const int value : Reversed(std::as_const(array)))
		order = order * 100 + value;
	CHECK(order == 302010);

	List<int> list = { 1, 2, 3 };
	order = 0;
	for (const int value : Reversed(list))
		order = order * 10 + value;
	CHECK(order == 321);

	int raw[] = { 7, 8 };
	order = 0;
	for (const int value : Reversed(raw))
		order = order * 10 + value;
	CHECK(order == 87);

	String text = "abc";
	String result;
	for (const char ch : Reversed(text))
		result.Append(ch);
	CHECK(result == "cba");
	CHECK(*text.rbegin() == 'c' && text.rend() - text.rbegin() == 3);

	// HashMap도 지운 적이 없으면 넣은 순서의 반대로 돈다
	HashMap<int, int> map;
	map.Add(1, 10);
	map.Add(2, 20);
	order = 0;
	for (const auto& [key, value] : Reversed(map))
		order = order * 100 + value;
	CHECK(order == 2010);
}
