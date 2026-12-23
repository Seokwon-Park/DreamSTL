#pragma once
#include <concepts>
#include <cstddef>
#include <type_traits>

#include "Core.h"
#include "String.h"
#include "StringView.h"
#include "ToString.h"    // Detail::PrintableNumber

// Format("{} / {}", current, max)처럼 값을 문자열에 끼워 넣는다. 형식이 틀리면 컴파일되지 않는다.
//
//   {}  {0}          순서대로 / 번호로. 한 문자열에서 섞을 수 없다
//   {:>8}            폭 8, 오른쪽 정렬. <는 왼쪽, ^는 가운데. 정렬 앞에 채울 글자를 쓸 수 있다: {:*^8}
//   {:+}  {:05}      부호 항상 표시 / 빈칸을 0으로 채움
//   {:x}  {:#x}      16진수 / 0x를 붙임. X, b, B, o도 있다
//   {:.2f}           소수점 아래 2자리. e, g도 있다. 문자열에 쓰면 앞에서부터 그만큼만: {:.3}
//   {{  }}           중괄호 자체
//
// 폭은 글자 수로 센다. 한글도 한 글자로 세므로 콘솔에서는 칸이 맞지 않을 수 있다
namespace DreamSTL
{
	// {} 안의 : 뒤를 풀어 놓은 것
	struct FormatSpec
	{
		char fill = ' ';
		char align = 0;           // '<', '>', '^'. 0이면 타입의 기본 정렬
		char sign = 0;            // '+', '-', ' '. 0이면 '-'와 같다
		char type = 0;            // 'x', 'f' 등. 0이면 타입의 기본 표기
		bool alternate = false;   // #
		bool zeroPad = false;     // 0
		int  width = 0;
		int  precision = -1;      // -1이면 지정하지 않음
	};

	// 타입마다 특수화해서 출력 방법을 정한다. 숫자, bool, char, 문자열, void*는 준비되어 있다
	//
	//   template<>
	//   struct DreamSTL::Formatter<Vector2>
	//   {
	//       static void Write(String& _out, const Vector2& _value, const FormatSpec&)
	//       {
	//           FormatTo(_out, "({}, {})", _value.x, _value.y);
	//       }
	//   };
	//
	// 폭과 정렬은 Write가 끝난 뒤에 알아서 맞추므로 신경 쓰지 않아도 된다. 그 밖의 {:.2f} 같은 형식도 받으려면
	// static constexpr bool Accepts(const FormatSpec&)를 추가해서 받을 수 있는지 알려 준다
	template<typename T>
	struct Formatter;

	template<typename T>
	concept Formattable = requires(String& _out, const T& _value, const FormatSpec& _spec)
	{
		Formatter<T>::Write(_out, _value, _spec);
	};

	// 컴파일할 때 검사를 마친 형식 문자열. 직접 만들 일은 없고, Format처럼 받아서 넘기는 함수를 만들 때 쓴다
	template<typename... Args>
	class FormatString
	{
	public:
		consteval FormatString(const char* _text);
		consteval FormatString(StringView _text);

		[[nodiscard]] constexpr StringView Get() const noexcept { return text; }

	private:
		StringView text;
	};

	// 타입을 지운 인자 하나. 값의 주소와 그 타입을 출력하는 함수를 묶었다
	struct FormatArgument
	{
		const void* value = nullptr;
		void (*write)(String& _out, const void* _value, const FormatSpec& _spec) = nullptr;
		char defaultAlign = '<';
	};

	// 인자 묶음을 가리키기만 한다. 원본보다 오래 살면 안 된다
	struct FormatArguments
	{
		const FormatArgument* data = nullptr;
		std::size_t           size = 0;
	};

	template<typename... Args>
	[[nodiscard]] String Format(FormatString<std::type_identity_t<Args>...> _format, const Args&... _args);

	// _out 뒤에 이어 쓴다. _out 자신이나 그 일부를 인자로 넘기면 안 된다
	template<typename... Args>
	void FormatTo(String& _out, FormatString<std::type_identity_t<Args>...> _format, const Args&... _args);

	// 템플릿이 아닌 함수로 인자를 넘길 때 쓴다: Write(_format.Get(), MakeFormatArguments(_args...))
	// 결과는 _args를 가리키므로 그 문장 안에서만 쓸 것
	template<typename... Args>
	[[nodiscard]] auto MakeFormatArguments(const Args&... _args) noexcept;

	// 형식을 실행 중에 검사한다. 틀렸으면 DS_ASSERT로 멈추고, Release에서는 틀린 곳 앞까지만 쓴다
	inline void VFormatTo(String& _out, StringView _format, FormatArguments _args);
}

#include "Format.inl"
