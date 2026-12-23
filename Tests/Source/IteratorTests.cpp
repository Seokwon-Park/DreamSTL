// Iterator.h 단위 테스트. 이 파일은 UTF-8이므로 /utf-8 옵션으로 컴파일해야 한다

#include <algorithm>
#include <functional>
#include <iterator>
#include <type_traits>

#include "DreamSTL/Array.h"
#include "DreamSTL/Iterator.h"
#include "DreamSTL/List.h"
#include "TestFramework.h"

using namespace DreamSTL;

namespace
{
	using ArrayIterator = Array<int>::Iterator;
	using ArrayConstIterator = Array<int>::ConstIterator;
	using ListIteratorType = List<int>::Iterator;

	// 종류
	static_assert(IsContiguousIterator<int*> && IsContiguousIterator<const int*>);
	static_assert(IsContiguousIterator<ArrayIterator> && IsContiguousIterator<ArrayConstIterator>);
	static_assert(IsBidirectionalIterator<ListIteratorType> && !IsRandomAccessIterator<ListIteratorType>);

	// 앞으로만 갈 수 있는 Iterator
	struct ForwardOnly
	{
		int* ptr = nullptr;
		int& operator*() const { return *ptr; }
		ForwardOnly& operator++() { ++ptr; return *this; }
		ForwardOnly operator++(int) { return { ptr++ }; }
		bool operator==(const ForwardOnly&) const = default;
	};
	static_assert(IsForwardIterator<ForwardOnly> && !IsBidirectionalIterator<ForwardOnly>);

	// Iterator가 아닌 것
	static_assert(!IsForwardIterator<int> && !IsForwardIterator<void*> && !IsForwardIterator<Array<int>>);

	// 타입
	static_assert(std::is_same_v<IteratorReference<ArrayIterator>, int&>);
	static_assert(std::is_same_v<IteratorReference<ArrayConstIterator>, const int&>);
	static_assert(std::is_same_v<IteratorValue<ArrayConstIterator>, int>);
	static_assert(std::is_same_v<IteratorValue<const int*>, int>);

	// 이름표(iterator_category)가 없어도 std 알고리즘에 넘길 수 있다
	static_assert(std::random_access_iterator<ArrayIterator> && std::bidirectional_iterator<ListIteratorType>);
	static_assert(std::is_same_v<std::iterator_traits<ArrayIterator>::iterator_category, std::random_access_iterator_tag>);
	static_assert(std::is_same_v<std::iterator_traits<ListIteratorType>::iterator_category, std::bidirectional_iterator_tag>);
}

TEST(Iterator, BeginEnd)
{
	int raw[] = { 3, 1, 2 };
	CHECK(Begin(raw) == raw && End(raw) == raw + 3);

	Array<int> array;
	for (int value : raw) array.Add(value);
	CHECK(Begin(array) == array.begin() && End(array) == array.end());

	const Array<int>& constArray = array;
	static_assert(std::is_same_v<decltype(Begin(constArray)), ArrayConstIterator>);
	CHECK(End(constArray) - Begin(constArray) == 3);
}

TEST(Iterator, StdAlgorithms)
{
	Array<int> array;
	for (int i = 0; i < 100; ++i) array.Add((i * 37) % 100);

	std::sort(array.begin(), array.end());
	CHECK(std::is_sorted(array.begin(), array.end()));
	CHECK(*std::lower_bound(array.begin(), array.end(), 42) == 42);
	CHECK(std::find(array.begin(), array.end(), 7) - array.begin() == 7);
}
