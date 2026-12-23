#pragma once
#include <compare>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>

namespace DreamSTL
{
	// 다른 Iterator를 감싸서 방향만 뒤집는다. T*, ContiguousIterator, ListIterator 등에 쓸 수 있다
	//
	//   [A] [B] [C]  (끝)
	//                 ^ rbegin()이 들고 있는 위치 = end()
	//             ^ *rbegin()이 읽는 원소 = C
	//
	// 원소가 아니라 그 다음 칸을 들고 있어야 rend()가 A보다 앞을 가리키지 않는다
	template<typename Iterator>
	class ReverseIterator
	{
	private:
		// 한 번에 여러 칸을 건너뛸 수 있는지. T*와 ContiguousIterator는 되고 ListIterator는 안 된다
		static constexpr bool IsRandomAccess = requires(Iterator& _it) { _it += 1; };

	public:
		// 거꾸로 가면 주소가 줄어들므로 contiguous는 될 수 없다
		// 태그는 std 알고리즘에 넘길 때 필요한 이름표일 뿐, 여기서는 쓰지 않는다
		using iterator_concept = std::conditional_t<IsRandomAccess, std::random_access_iterator_tag, std::bidirectional_iterator_tag>;
		using iterator_category = iterator_concept;
		using reference = decltype(*std::declval<Iterator&>());
		using value_type = std::remove_cvref_t<reference>;
		using difference_type = std::ptrdiff_t;
		using pointer = std::remove_reference_t<reference>*;

	public:
		constexpr ReverseIterator() noexcept = default;
		constexpr explicit ReverseIterator(Iterator _base) noexcept : base(_base) {}

		// Iterator -> ConstIterator 변환만 허용
		template<typename U>
			requires (!std::is_same_v<U, Iterator> && std::is_convertible_v<const U&, Iterator>)
		constexpr ReverseIterator(const ReverseIterator<U>& _other) noexcept : base(_other.Base()) {}

		// 역참조. 들고 있는 위치의 한 칸 앞을 읽는다
		[[nodiscard]] constexpr reference operator*() const noexcept;
		[[nodiscard]] constexpr pointer   operator->() const noexcept;
		[[nodiscard]] constexpr reference operator[](difference_type _offset) const noexcept requires IsRandomAccess;

		// 증감. 감싼 Iterator를 반대로 움직인다
		constexpr ReverseIterator& operator++() noexcept;
		constexpr ReverseIterator  operator++(int) noexcept;
		constexpr ReverseIterator& operator--() noexcept;
		constexpr ReverseIterator  operator--(int) noexcept;

		// 산술 연산자
		constexpr ReverseIterator& operator+=(difference_type _offset) noexcept requires IsRandomAccess;
		constexpr ReverseIterator& operator-=(difference_type _offset) noexcept requires IsRandomAccess;

		[[nodiscard]] constexpr ReverseIterator operator+(difference_type _offset) const noexcept requires IsRandomAccess;
		[[nodiscard]] constexpr ReverseIterator operator-(difference_type _offset) const noexcept requires IsRandomAccess;

		// 아래는 클래스 템플릿의 friend이거나 requires가 복잡해서 예외적으로 본문 포함

		// n + it
		[[nodiscard]] friend constexpr ReverseIterator operator+(difference_type _offset, const ReverseIterator& _it) noexcept requires IsRandomAccess
		{
			return _it + _offset;
		}

		// it1 - it2 (Iterator와 ConstIterator 사이도 가능). 방향이 반대라 순서를 바꿔 뺀다
		template<typename U>
			requires requires(const U& _u, const Iterator& _it) { _u - _it; }
		[[nodiscard]] constexpr difference_type operator-(const ReverseIterator<U>& _other) const noexcept
		{
			return _other.Base() - base;
		}

		// 비교 (!=, <, <=, >, >=는 자동 생성)
		template<typename U>
			requires requires(const U& _u, const Iterator& _it) { _it == _u; }
		[[nodiscard]] constexpr bool operator==(const ReverseIterator<U>& _other) const noexcept
		{
			return base == _other.Base();
		}

		template<typename U>
			requires requires(const U& _u, const Iterator& _it) { _u <=> _it; }
		[[nodiscard]] constexpr auto operator<=>(const ReverseIterator<U>& _other) const noexcept
		{
			return _other.Base() <=> base;
		}

		// 감싼 Iterator. 역참조하는 원소보다 한 칸 뒤를 가리킨다
		[[nodiscard]] constexpr Iterator Base() const noexcept { return base; }

	private:
		Iterator base{};
	};

	namespace Detail
	{
		// Reversed의 결과. 직접 쓰지 말 것
		template<typename Iterator>
		struct ReversedRange
		{
			ReverseIterator<Iterator> first;
			ReverseIterator<Iterator> last;

			[[nodiscard]] constexpr ReverseIterator<Iterator> begin() const noexcept { return first; }
			[[nodiscard]] constexpr ReverseIterator<Iterator> end() const noexcept { return last; }
		};
	}

	// 범위 기반 for에서 거꾸로 돌 때 사용: for (auto& object : Reversed(objects))
	// 컨테이너를 복사하지 않고 가리키기만 하므로, 도는 동안 원본이 살아 있어야 한다
	template<typename Range>
	[[nodiscard]] constexpr auto Reversed(Range& _range) noexcept;

	// 임시 객체는 for가 시작되기 전에 사라지므로 막는다
	template<typename Range>
	void Reversed(const Range&& _range) = delete;
}

#include "ReverseIterator.inl"
