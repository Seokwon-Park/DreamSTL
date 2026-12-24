#pragma once
#include <cstddef>
#include <type_traits>
#include <utility>

#include "Utility.h"

namespace DreamSTL
{
	// *it의 타입. 보통 T& 또는 const T&
	template<typename Iterator>
	using IteratorReference = decltype(*std::declval<Iterator&>());

	// 원소의 타입. const와 &를 뗀 T
	template<typename Iterator>
	using IteratorValue = std::remove_cvref_t<IteratorReference<Iterator>>;

	// Iterator의 종류. 이름표를 적어 두지 않고, 필요한 연산이 실제로 되는지를 본다.
	// 아래로 갈수록 할 수 있는 일이 많고, 위의 조건을 모두 포함한다

	// 앞으로 한 칸씩: *it, ++it, it1 == it2          예) 단방향 연결 리스트
	template<typename Iterator>
	concept IsForwardIterator =
		std::is_copy_constructible_v<Iterator> &&
		requires(Iterator& _it, const Iterator& _other)
		{
			*_it;
			_it++;
			requires !std::is_void_v<IteratorReference<Iterator>>;
			requires std::is_same_v<decltype(++_it), Iterator&>;
			requires std::is_convertible_v<decltype(_other == _other), bool>;
		};

	// 뒤로도 한 칸씩: --it                            예) List
	template<typename Iterator>
	concept IsBidirectionalIterator =
		IsForwardIterator<Iterator> &&
		requires(Iterator& _it)
		{
			_it--;
			requires std::is_same_v<decltype(--_it), Iterator&>;
		};

	// 여러 칸을 한 번에: it + n, it1 - it2, it[n], <
	template<typename Iterator>
	concept IsRandomAccessIterator =
		IsBidirectionalIterator<Iterator> &&
		requires(Iterator& _it, const Iterator& _other, std::ptrdiff_t _offset)
		{
			requires std::is_same_v<decltype(_it += _offset), Iterator&>;
			requires std::is_same_v<decltype(_it -= _offset), Iterator&>;
			requires std::is_same_v<decltype(_other + _offset), Iterator>;
			requires std::is_same_v<decltype(_other - _offset), Iterator>;
			requires std::is_convertible_v<decltype(_other - _other), std::ptrdiff_t>;
			requires std::is_convertible_v<decltype(_other < _other), bool>;
			_other[_offset];
		};

	// 원소가 메모리에 붙어 있어 memcpy를 쓸 수 있다. 예) Array, HashMap
	// T*이거나, Get()으로 T*를 꺼낼 수 있다.
	// 거꾸로 도는 ReverseIterator는 해당하지 않는다
	template<typename Iterator>
	concept IsContiguousIterator =
		IsRandomAccessIterator<Iterator> &&
		(std::is_pointer_v<Iterator> ||
		requires(const Iterator& _it)
		{
			requires std::is_same_v<decltype(_it.Get()), RemoveReference<IteratorReference<Iterator>>*>;
		});

	// 범위의 시작과 끝. int raw[3] 같은 C 배열에도 쓸 수 있다
	template<typename Range>
	[[nodiscard]] constexpr auto Begin(Range& _range) noexcept -> decltype(_range.begin()) { return _range.begin(); }

	template<typename Range>
	[[nodiscard]] constexpr auto End(Range& _range) noexcept -> decltype(_range.end()) { return _range.end(); }

	template<typename T, std::size_t Count>
	[[nodiscard]] constexpr T* Begin(T(&_array)[Count]) noexcept { return _array; }

	template<typename T, std::size_t Count>
	[[nodiscard]] constexpr T* End(T(&_array)[Count]) noexcept { return _array + Count; }
}
