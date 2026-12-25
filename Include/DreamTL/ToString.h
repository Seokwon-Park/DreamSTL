#pragma once
#include <charconv>
#include <concepts>
#include <type_traits>

#include "Core.h"
#include "String.h"

// <charconv>가 무거워서 String.h에 넣지 않고 따로 둔다. 숫자를 문자열로 바꾸는 곳에서만 포함할 것
namespace DreamTL
{
	namespace Detail
	{
		// bool과 글자 타입은 숫자로 찍히면 실수일 때가 많아서 받지 않는다. signed char, unsigned char는 8비트 정수로 본다
		template<typename T>
		concept PrintableNumber = std::is_arithmetic_v<T>
			&& !std::same_as<T, bool>
			&& !std::same_as<T, char>
			&& !std::same_as<T, wchar_t>
			&& !std::same_as<T, char8_t>
			&& !std::same_as<T, char16_t>
			&& !std::same_as<T, char32_t>;
	}

	// 정수는 10진수로, 실수는 다시 읽었을 때 같은 값이 되는 가장 짧은 표기로 바꾼다 (0.1f -> "0.1", 1e20 -> "1e+20").
	// 로캘의 영향을 받지 않는다. 15자까지는 String이 할당하지 않으므로 대부분 할당 없이 끝난다
	template<Detail::PrintableNumber T>
	[[nodiscard]] inline String ToString(T _value)
	{
		char buffer[32];   // 64비트 정수는 최대 20자, double의 가장 짧은 표기는 최대 24자
		const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), _value);
		DTL_ASSERT(result.ec == std::errc());

		return String(buffer, static_cast<String::SizeType>(result.ptr - buffer));
	}
}
