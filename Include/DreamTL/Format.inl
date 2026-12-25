#pragma once
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#include "Format.h"

namespace DreamTL
{
	namespace Detail
	{
		// ───────────── 형식 문자열 해석. 컴파일할 때와 실행할 때 같은 코드를 쓴다 ─────────────
		enum class FormatError
		{
			None,
			UnmatchedBrace,
			InvalidSpec,
			MixedIndexing,
			MissingArgument,
			UnusedArgument,
			SpecNotAllowedForType,
		};

		constexpr int MaxFormatNumber = 9999;   // 폭과 정밀도의 최댓값

		// 숫자를 읽는다. 숫자가 없거나 너무 크면 -1
		constexpr int ParseFormatNumber(const char*& _cursor, const char* _end)
		{
			int number = -1;
			while (_cursor != _end && *_cursor >= '0' && *_cursor <= '9')
			{
				number = (number < 0 ? 0 : number * 10) + (*_cursor - '0');
				if (number > MaxFormatNumber)
					return -1;
				++_cursor;
			}
			return number;
		}

		constexpr bool IsFormatAlign(char _ch)
		{
			return _ch == '<' || _ch == '>' || _ch == '^';
		}

		// : 바로 뒤에서 시작해 } 앞에서 멈춘다
		constexpr bool ParseFormatSpec(const char*& _cursor, const char* _end, FormatSpec& _spec)
		{
			// 순서: [[채움]정렬][부호][#][0][폭][.정밀도][종류]
			const auto accept = [&](char _ch)
				{
					if (_cursor == _end || *_cursor != _ch)
						return false;
					++_cursor;
					return true;
				};

			if (_end - _cursor >= 2 && IsFormatAlign(_cursor[1]))
			{
				_spec.fill = _cursor[0];
				_spec.align = _cursor[1];
				_cursor += 2;

				// 여러 바이트짜리 글자(한글 등)는 채움 글자로 쓸 수 없다
				if (_spec.fill == '{' || _spec.fill == '}' || static_cast<unsigned char>(_spec.fill) >= 0x80)
					return false;
			}
			else if (_cursor != _end && IsFormatAlign(*_cursor))
			{
				_spec.align = *_cursor++;
			}

			if (_cursor != _end && (*_cursor == '+' || *_cursor == '-' || *_cursor == ' '))
				_spec.sign = *_cursor++;

			_spec.alternate = accept('#');
			_spec.zeroPad = accept('0');

			if (_cursor != _end && *_cursor >= '0' && *_cursor <= '9')
			{
				_spec.width = ParseFormatNumber(_cursor, _end);
				if (_spec.width < 0)
					return false;
			}

			if (accept('.'))
			{
				_spec.precision = ParseFormatNumber(_cursor, _end);
				if (_spec.precision < 0)
					return false;
			}

			if (_cursor != _end && *_cursor != '}')
				_spec.type = *_cursor++;

			return _cursor != _end && *_cursor == '}';
		}

		// { 바로 뒤에서 시작해 }까지 읽는다. 번호가 없으면 _index는 -1
		constexpr FormatError ParseFormatField(const char*& _cursor, const char* _end, int& _index, FormatSpec& _spec)
		{
			_index = -1;
			if (_cursor != _end && *_cursor >= '0' && *_cursor <= '9')
			{
				_index = ParseFormatNumber(_cursor, _end);
				if (_index < 0)
					return FormatError::InvalidSpec;
			}

			if (_cursor != _end && *_cursor == ':')
			{
				++_cursor;
				if (!ParseFormatSpec(_cursor, _end, _spec))
					return FormatError::InvalidSpec;
			}

			if (_cursor == _end)
				return FormatError::UnmatchedBrace;
			if (*_cursor != '}')
				return FormatError::InvalidSpec;

			++_cursor;
			return FormatError::None;
		}

		// 형식 문자열을 처음부터 끝까지 읽으면서 글자 부분은 _onText에, {}는 _onField에 넘긴다
		template<typename OnText, typename OnField>
		constexpr FormatError ParseFormat(StringView _format, OnText&& _onText, OnField&& _onField)
		{
			const char*       cursor = _format.begin();
			const char* const end = _format.end();
			int  nextIndex = 0;
			bool usesAutomatic = false;
			bool usesManual = false;

			while (cursor != end)
			{
				const char* const textStart = cursor;
				while (cursor != end && *cursor != '{' && *cursor != '}')
					++cursor;
				if (cursor != textStart)
					_onText(StringView(textStart, static_cast<StringView::SizeType>(cursor - textStart)));
				if (cursor == end)
					break;

				const char brace = *cursor++;
				if (cursor != end && *cursor == brace)   // {{ 또는 }}
				{
					_onText(StringView(cursor, 1));
					++cursor;
					continue;
				}
				if (brace == '}')
					return FormatError::UnmatchedBrace;

				int index = -1;
				FormatSpec spec;
				if (const FormatError error = ParseFormatField(cursor, end, index, spec); error != FormatError::None)
					return error;

				(index < 0 ? usesAutomatic : usesManual) = true;
				if (usesAutomatic && usesManual)
					return FormatError::MixedIndexing;
				if (index < 0)
					index = nextIndex++;

				if (const FormatError error = _onField(static_cast<std::size_t>(index), spec); error != FormatError::None)
					return error;
			}
			return FormatError::None;
		}

		// 폭, 정렬, 채움만 썼는지. 이것들은 모든 타입에서 쓸 수 있다
		constexpr bool HasOnlyLayout(const FormatSpec& _spec)
		{
			return _spec.sign == 0 && !_spec.alternate && !_spec.zeroPad && _spec.precision < 0 && _spec.type == 0;
		}

		template<typename T>
		constexpr bool AcceptsFormat(const FormatSpec& _spec)
		{
			if constexpr (requires { { Formatter<T>::Accepts(_spec) } -> std::convertible_to<bool>; })
				return HasOnlyLayout(_spec) || Formatter<T>::Accepts(_spec);
			else
				return HasOnlyLayout(_spec);
		}

		template<typename... Args>
		constexpr FormatError CheckFormat(StringView _format)
		{
			using AcceptsFunction = bool (*)(const FormatSpec&);
			constexpr std::size_t count = sizeof...(Args);
			constexpr AcceptsFunction accepts[count + 1] = { &AcceptsFormat<Args>..., nullptr };
			bool isUsed[count + 1] = {};

			const FormatError error = ParseFormat(_format, [](StringView) {}, [&](std::size_t _index, const FormatSpec& _spec)
				{
					if (_index >= count)
						return FormatError::MissingArgument;
					if (!accepts[_index](_spec))
						return FormatError::SpecNotAllowedForType;
					isUsed[_index] = true;
					return FormatError::None;
				});
			if (error != FormatError::None)
				return error;

			for (std::size_t i = 0; i < count; ++i)
			{
				if (!isUsed[i])
					return FormatError::UnusedArgument;
			}
			return FormatError::None;
		}

		// constexpr이 아니라서 컴파일할 때 부르면 컴파일이 멈추고, 오류 메시지에 함수 이름이 나온다
		inline void Format_Error_UnmatchedBrace() {}               // { 와 } 의 짝이 맞지 않는다
		inline void Format_Error_InvalidSpec() {}                  // {} 안을 해석할 수 없다
		inline void Format_Error_MixedAutomaticAndManualIndex() {} // {}와 {0}을 섞었다
		inline void Format_Error_TooFewArguments() {}              // {}보다 인자가 적다
		inline void Format_Error_UnusedArgument() {}               // 쓰이지 않는 인자가 있다
		inline void Format_Error_SpecNotAllowedForThisType() {}    // 이 타입에는 쓸 수 없는 형식이다. 예: 문자열에 {:x}

		consteval StringView ValidateFormat(StringView _text, FormatError _error)
		{
			switch (_error)
			{
			case FormatError::None:                  break;
			case FormatError::UnmatchedBrace:        Format_Error_UnmatchedBrace(); break;
			case FormatError::InvalidSpec:           Format_Error_InvalidSpec(); break;
			case FormatError::MixedIndexing:         Format_Error_MixedAutomaticAndManualIndex(); break;
			case FormatError::MissingArgument:       Format_Error_TooFewArguments(); break;
			case FormatError::UnusedArgument:        Format_Error_UnusedArgument(); break;
			case FormatError::SpecNotAllowedForType: Format_Error_SpecNotAllowedForThisType(); break;
			}
			return _text;
		}

		// ───────────── 출력 ─────────────
		inline void AppendRepeated(String& _out, char _ch, int _count)
		{
			if (_count > 0)
				_out.Resize(_out.Size() + static_cast<String::SizeType>(_count), _ch);
		}

		// UTF-8에서 글자의 첫 바이트인지. 이어지는 바이트는 10xxxxxx다
		constexpr bool IsFirstByteOfCharacter(char _ch)
		{
			return (static_cast<unsigned char>(_ch) & 0xC0) != 0x80;
		}

		inline int CountCharacters(StringView _view)
		{
			int count = 0;
			for (const char ch : _view)
				count += IsFirstByteOfCharacter(ch);
			return count;
		}

		// _start부터 끝까지를 폭에 맞춘다. 뒤에 빈칸을 붙인 다음 필요한 만큼 글자를 뒤로 민다
		inline void ApplyFormatWidth(String& _out, String::SizeType _start, const FormatSpec& _spec, char _defaultAlign)
		{
			const StringView written = StringView(_out).Substring(_start);
			const int padding = _spec.width - CountCharacters(written);
			if (padding <= 0)
				return;

			const std::size_t length = written.Size();
			const char align = _spec.align != 0 ? _spec.align : _defaultAlign;
			const int left = align == '<' ? 0 : align == '>' ? padding : padding / 2;

			AppendRepeated(_out, _spec.fill, padding);
			if (left > 0)
			{
				char* const begin = _out.Data() + _start;
				std::memmove(begin + left, begin, length);
				std::memset(begin, _spec.fill, static_cast<std::size_t>(left));
			}
		}

		// 부호, 접두어(0x 등), 0 채움, 숫자 순서로 쓴다
		inline void AppendNumber(String& _out, bool _isNegative, StringView _prefix, StringView _digits, const FormatSpec& _spec, bool _allowZeroPad)
		{
			const char sign = _isNegative ? '-' : (_spec.sign == '+' || _spec.sign == ' ') ? _spec.sign : '\0';
			if (sign != '\0')
				_out.Append(sign);
			_out.Append(_prefix);

			// 정렬을 직접 정했으면 0 채움은 무시한다
			if (_spec.zeroPad && _spec.align == 0 && _allowZeroPad)
				AppendRepeated(_out, '0', _spec.width - (sign != '\0') - static_cast<int>(_prefix.Size() + _digits.Size()));

			_out.Append(_digits);
		}

		inline void AppendInteger(String& _out, bool _isNegative, unsigned long long _magnitude, const FormatSpec& _spec)
		{
			int base = 10;
			StringView prefix;
			switch (_spec.type)
			{
			case 'x': base = 16; prefix = "0x"; break;
			case 'X': base = 16; prefix = "0X"; break;
			case 'b': base = 2;  prefix = "0b"; break;
			case 'B': base = 2;  prefix = "0B"; break;
			case 'o': base = 8;  prefix = _magnitude != 0 ? "0" : ""; break;
			default: break;
			}

			char buffer[64];   // 2진수가 가장 길다
			char* const end = std::to_chars(buffer, buffer + sizeof(buffer), _magnitude, base).ptr;
			if (_spec.type == 'X')
			{
				for (char* it = buffer; it != end; ++it)
				{
					if (*it >= 'a')
						*it -= 'a' - 'A';
				}
			}

			const StringView digits(buffer, static_cast<StringView::SizeType>(end - buffer));
			AppendNumber(_out, _isNegative, _spec.alternate ? prefix : StringView(), digits, _spec, true);
		}

		template<typename Float>
		std::to_chars_result WriteFloat(char* _begin, char* _end, Float _value, const FormatSpec& _spec)
		{
			if (_spec.type == 0 && _spec.precision < 0)
				return std::to_chars(_begin, _end, _value);   // 다시 읽었을 때 같은 값이 되는 가장 짧은 표기

			const std::chars_format format = _spec.type == 'f' ? std::chars_format::fixed
				: _spec.type == 'e' ? std::chars_format::scientific
				: std::chars_format::general;
			return std::to_chars(_begin, _end, _value, format, _spec.precision < 0 ? 6 : _spec.precision);
		}

		template<typename Float>
		void AppendFloat(String& _out, Float _value, const FormatSpec& _spec)
		{
			const bool isNegative = std::signbit(_value);   // -0.0도 음수로 표시한다
			if (!std::isfinite(_value))
			{
				AppendNumber(_out, isNegative, "", std::isnan(_value) ? "nan" : "inf", _spec, false);
				return;
			}

			const Float magnitude = std::fabs(_value);
			char buffer[128];
			std::to_chars_result result = WriteFloat(buffer, buffer + sizeof(buffer), magnitude, _spec);
			if (result.ec == std::errc())
			{
				AppendNumber(_out, isNegative, "", StringView(buffer, static_cast<StringView::SizeType>(result.ptr - buffer)), _spec, true);
				return;
			}

			// {:f}로 1e300을 쓰거나 정밀도가 아주 크면 여기로 온다
			String large;
			large.Resize(static_cast<String::SizeType>(std::numeric_limits<Float>::max_exponent10 + (_spec.precision < 0 ? 6 : _spec.precision) + 16));
			result = WriteFloat(large.Data(), large.Data() + large.Size(), magnitude, _spec);
			DTL_ASSERT(result.ec == std::errc());
			AppendNumber(_out, isNegative, "", StringView(large.Data(), static_cast<StringView::SizeType>(result.ptr - large.Data())), _spec, true);
		}

		template<typename T>
		constexpr char DefaultFormatAlign()
		{
			if constexpr (requires { { Formatter<T>::AlignsRight } -> std::convertible_to<bool>; })
				return Formatter<T>::AlignsRight ? '>' : '<';
			else
				return '<';
		}

		template<typename T>
		void WriteFormatArgument(String& _out, const void* _value, const FormatSpec& _spec)
		{
			Formatter<T>::Write(_out, *static_cast<const T*>(_value), _spec);
		}

		template<std::size_t Count>
		struct FormatArgumentStorage
		{
			FormatArgument items[Count == 0 ? 1 : Count];

			operator FormatArguments() const noexcept { return { items, Count }; }
		};
	}

	// ───────────── 기본 타입 ─────────────
	template<Detail::PrintableNumber T>
	struct Formatter<T>
	{
		static constexpr bool AlignsRight = true;

		static constexpr bool Accepts(const FormatSpec& _spec)
		{
			if constexpr (std::is_integral_v<T>)
				return _spec.precision < 0 && (_spec.type == 0 || StringView("dxXbBo").Contains(StringView(&_spec.type, 1)));
			else
				return !_spec.alternate && (_spec.type == 0 || _spec.type == 'f' || _spec.type == 'e' || _spec.type == 'g');
		}

		static void Write(String& _out, T _value, const FormatSpec& _spec)
		{
			if constexpr (std::is_floating_point_v<T>)
			{
				Detail::AppendFloat(_out, _value, _spec);
			}
			else if constexpr (std::is_signed_v<T>)
			{
				// 가장 작은 음수는 부호를 뒤집으면 넘치므로 부호 없는 타입에서 뒤집는다
				const unsigned long long bits = static_cast<unsigned long long>(static_cast<long long>(_value));
				Detail::AppendInteger(_out, _value < 0, _value < 0 ? 0ull - bits : bits, _spec);
			}
			else
			{
				Detail::AppendInteger(_out, false, _value, _spec);
			}
		}
	};

	template<>
	struct Formatter<StringView>
	{
		static constexpr bool Accepts(const FormatSpec& _spec)
		{
			return _spec.sign == 0 && !_spec.alternate && !_spec.zeroPad && (_spec.type == 0 || _spec.type == 's');
		}

		static void Write(String& _out, StringView _value, const FormatSpec& _spec)
		{
			if (_spec.precision >= 0)
			{
				// 글자 중간에서 자르지 않는다
				StringView::SizeType length = 0;
				int count = 0;
				for (; length < _value.Size(); ++length)
				{
					if (Detail::IsFirstByteOfCharacter(_value[length]) && ++count > _spec.precision)
						break;
				}
				_value = _value.Left(length);
			}
			_out.Append(_value);
		}
	};

	template<typename Allocator>
	struct Formatter<BasicString<Allocator>> : Formatter<StringView> {};

	template<>
	struct Formatter<const char*> : Formatter<StringView> {};

	template<>
	struct Formatter<char*> : Formatter<StringView> {};

	template<std::size_t N>
	struct Formatter<char[N]> : Formatter<StringView> {};   // 첫 '\0'까지

	template<>
	struct Formatter<char>
	{
		static constexpr bool Accepts(const FormatSpec& _spec)
		{
			return _spec.sign == 0 && !_spec.alternate && !_spec.zeroPad && _spec.precision < 0 && _spec.type == 'c';
		}

		static void Write(String& _out, char _value, const FormatSpec&) { _out.Append(_value); }
	};

	template<>
	struct Formatter<bool>
	{
		static void Write(String& _out, bool _value, const FormatSpec&) { _out.Append(_value ? StringView("true") : StringView("false")); }
	};

	// 다른 포인터는 실수로 넣기 쉬우므로 받지 않는다. 주소를 찍으려면 void*로 바꿔서 넘길 것
	template<>
	struct Formatter<const void*>
	{
		static constexpr bool AlignsRight = true;

		static void Write(String& _out, const void* _value, const FormatSpec&)
		{
			FormatSpec hex;
			hex.type = 'x';
			hex.alternate = true;
			Detail::AppendInteger(_out, false, reinterpret_cast<std::uintptr_t>(_value), hex);
		}
	};

	template<>
	struct Formatter<void*> : Formatter<const void*> {};

	template<>
	struct Formatter<std::nullptr_t> : Formatter<const void*> {};

	// ───────────── 함수 ─────────────
	template<typename... Args>
	consteval FormatString<Args...>::FormatString(const char* _text) : FormatString(StringView(_text))
	{
	}

	template<typename... Args>
	consteval FormatString<Args...>::FormatString(StringView _text)
	{
		static_assert((Formattable<Args> && ...), "{}에 넣을 수 없는 타입이 있다. DreamTL::Formatter<T>를 특수화할 것");
		text = Detail::ValidateFormat(_text, Detail::CheckFormat<Args...>(_text));
	}

	template<typename... Args>
	inline auto MakeFormatArguments(const Args&... _args) noexcept
	{
		return Detail::FormatArgumentStorage<sizeof...(Args)>{ { FormatArgument{ &_args, &Detail::WriteFormatArgument<Args>, Detail::DefaultFormatAlign<Args>() }... } };
	}

	template<typename... Args>
	inline void FormatTo(String& _out, FormatString<std::type_identity_t<Args>...> _format, const Args&... _args)
	{
		VFormatTo(_out, _format.Get(), MakeFormatArguments(_args...));
	}

	template<typename... Args>
	inline String Format(FormatString<std::type_identity_t<Args>...> _format, const Args&... _args)
	{
		String result;

		// 형식 문자열이 이미 객체 안에 들어가지 않는 길이면 여러 번 재할당하지 않도록 인자마다 8자쯤 더해 한 번에 확보한다
		const StringView format = _format.Get();
		if (format.Size() > result.Capacity())
			result.Reserve(format.Size() + static_cast<String::SizeType>(sizeof...(Args) * 8));

		VFormatTo(result, format, MakeFormatArguments(_args...));
		return result;
	}

	inline void VFormatTo(String& _out, StringView _format, FormatArguments _args)
	{
		[[maybe_unused]] const Detail::FormatError error = Detail::ParseFormat(_format,
			[&](StringView _text) { _out.Append(_text); },
			[&](std::size_t _index, const FormatSpec& _spec)
			{
				if (_index >= _args.size)
					return Detail::FormatError::MissingArgument;

				const FormatArgument& argument = _args.data[_index];
				DTL_ASSERT(argument.value != &_out);   // 쓰는 도중에 내용이 바뀐다

				const String::SizeType start = _out.Size();
				argument.write(_out, argument.value, _spec);
				if (_spec.width > 0)
					Detail::ApplyFormatWidth(_out, start, _spec, argument.defaultAlign);
				return Detail::FormatError::None;
			});
		DTL_ASSERT(error == Detail::FormatError::None);
	}
}
