#pragma once
#include <type_traits>

#include "Core.h"

namespace DreamSTL
{
	namespace Detail
	{
		template<typename T> struct RemoveReferenceTraits { using Type = T; };
		template<typename T> struct RemoveReferenceTraits<T&> { using Type = T; };
		template<typename T> struct RemoveReferenceTraits<T&&> { using Type = T; };

		template<typename T> inline constexpr bool IsLvalueReference = false;
		template<typename T> inline constexpr bool IsLvalueReference<T&> = true;
	}

	// String&, String&& -> String
	template<typename T>
	using RemoveReference = typename Detail::RemoveReferenceTraits<T>::Type;

	// Move와 Forward는 타입만 바꾼다. 실제로 옮기는 것은 이동 생성자와 이동 대입이다.
	// DreamSTL 안에서는 DreamSTL::Move처럼 전부 적을 것. Move(enemy)라고 쓰면
	// 사용자가 만든 void Move(Enemy&)가 대신 불릴 수 있다.

	// "이 값은 이제 가져가도 된다"고 표시한다
	template<typename T>
	[[nodiscard]] DS_CAST_FUNCTION constexpr RemoveReference<T>&& Move(T&& _value) noexcept
	{
		return static_cast<RemoveReference<T>&&>(_value);
	}

	// 받은 그대로 넘긴다. 변수로 받았으면 T&, 임시 값으로 받았으면 T&&가 된다
	template<typename T>
	[[nodiscard]] DS_CAST_FUNCTION constexpr T&& Forward(RemoveReference<T>& _value) noexcept
	{
		return static_cast<T&&>(_value);
	}

	// 함수의 결과처럼 이름 없는 값을 바로 넘길 때. 임시 값을 T&로 바꾸는 것은 막는다
	template<typename T>
		requires (!Detail::IsLvalueReference<T>)
	[[nodiscard]] DS_CAST_FUNCTION constexpr T&& Forward(RemoveReference<T>&& _value) noexcept
	{
		return static_cast<T&&>(_value);
	}

	// 두 값을 맞바꾼다. 복사하지 않고 세 번 옮긴다.
	// 타입마다 따로 만든 swap은 찾지 않는다. 이동 생성자와 이동 대입만 있으면 된다
	template<typename T>
	constexpr void Swap(T& _a, T& _b) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>)
	{
		T temp = DreamSTL::Move(_a);
		_a = DreamSTL::Move(_b);
		_b = DreamSTL::Move(temp);
	}
}
