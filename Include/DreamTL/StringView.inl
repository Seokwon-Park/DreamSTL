#pragma once
#include <bit>
#include <cstring>
#include <type_traits>

#include "Algorithm.h"
#include "StringView.h"

// strlen, memcmp, SSE2는 컴파일 타임에 쓸 수 없다. 그래서 컴파일 타임에는 단순한 반복문을,
// 실행 중에는 빠른 함수를 쓰도록 std::is_constant_evaluated()로 나눈다.
namespace DreamTL
{
	namespace Detail
	{
		[[nodiscard]] constexpr char ToLowerAscii(char _ch) noexcept
		{
			return (_ch >= 'A' && _ch <= 'Z') ? static_cast<char>(_ch + ('a' - 'A')) : _ch;
		}

		[[nodiscard]] constexpr char ToUpperAscii(char _ch) noexcept
		{
			return (_ch >= 'a' && _ch <= 'z') ? static_cast<char>(_ch - ('a' - 'A')) : _ch;
		}

		// std::isspace는 로캘을 보고, 음수 char(한글 UTF-8 바이트)를 넣으면 잘못된 동작이라 쓰지 않는다
		[[nodiscard]] constexpr bool IsSpaceAscii(char _ch) noexcept
		{
			return _ch == ' ' || (_ch >= '\t' && _ch <= '\r');   // \t \n \v \f \r
		}

		[[nodiscard]] constexpr std::size_t StringLength(const char* _str) noexcept
		{
			if (std::is_constant_evaluated())
			{
				std::size_t length = 0;
				while (_str[length] != '\0')
					++length;
				return length;
			}
			return std::strlen(_str);
		}

		// char의 부호는 컴파일러마다 다르므로 memcmp처럼 unsigned char로 비교한다
		[[nodiscard]] constexpr int CompareChars(const char* _lhs, const char* _rhs, std::size_t _count) noexcept
		{
			if (std::is_constant_evaluated())
			{
				for (std::size_t i = 0; i < _count; ++i)
				{
					const unsigned char l = static_cast<unsigned char>(_lhs[i]);
					const unsigned char r = static_cast<unsigned char>(_rhs[i]);
					if (l != r)
						return l < r ? -1 : 1;
				}
				return 0;
			}
			return std::memcmp(_lhs, _rhs, _count);
		}

		// [_first, _last)에서 _target이 처음 나오는 주소. 없으면 _last.
		// 2 <= _length <= _last - _first 여야 한다.
		[[nodiscard]] inline const char* FindSubstring(const char* _first, const char* _last, const char* _target, std::size_t _length) noexcept
		{
			const char* const lastStart = _last - _length;   // _target이 들어갈 수 있는 마지막 시작 위치

#if DTL_HAS_SSE2
			// 시작 위치 16개를 한 번에 보면서 첫 글자와 끝 글자가 모두 맞는 곳만 memcmp로 확인한다.
			// 첫 글자만 보면 영어의 'e'처럼 흔한 글자에서 헛된 확인이 너무 많아진다.
			const __m128i firstKey = Broadcast(_target[0]);
			const __m128i lastKey = Broadcast(_target[_length - 1]);

			for (; lastStart - _first >= 15; _first += 16)
			{
				const __m128i match = _mm_and_si128(CompareBlock(_first, firstKey), CompareBlock(_first + _length - 1, lastKey));

				for (unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(match)); mask != 0; mask &= mask - 1)
				{
					const char* candidate = _first + std::countr_zero(mask);
					if (std::memcmp(candidate + 1, _target + 1, _length - 2) == 0)
						return candidate;
				}
			}
#endif
			for (; _first <= lastStart; ++_first)
			{
				if (*_first == _target[0] && std::memcmp(_first, _target, _length) == 0)
					return _first;
			}
			return _last;
		}

		// 글자 집합. 글자 값 256개를 비트 하나씩으로 표시해서, 집합이 커도 확인은 한 번에 끝난다
		class CharSet
		{
		public:
			constexpr explicit CharSet(StringView _chars) noexcept
			{
				for (char ch : _chars)
				{
					const unsigned char value = static_cast<unsigned char>(ch);
					bits[value / 64] |= 1ull << (value % 64);
				}
			}

			[[nodiscard]] constexpr bool Contains(char _ch) const noexcept
			{
				const unsigned char value = static_cast<unsigned char>(_ch);
				return (bits[value / 64] >> (value % 64) & 1) != 0;
			}

		private:
			unsigned long long bits[4] = {};
		};

		// _isInSet이 true면 집합에 있는 글자를, false면 없는 글자를 찾는다
		[[nodiscard]] constexpr StringView::SizeType FindCharFrom(StringView _view, CharSet _set, bool _isInSet, StringView::SizeType _start) noexcept
		{
			const char* const data = _view.Data();
			for (StringView::SizeType i = _start; i < _view.Size(); ++i)
			{
				if (_set.Contains(data[i]) == _isInSet)
					return i;
			}
			return StringView::InvalidIndex;
		}

		[[nodiscard]] constexpr StringView::SizeType FindLastChar(StringView _view, CharSet _set, bool _isInSet) noexcept
		{
			const char* const data = _view.Data();
			for (StringView::SizeType i = _view.Size(); i > 0; --i)
			{
				if (_set.Contains(data[i - 1]) == _isInSet)
					return i - 1;
			}
			return StringView::InvalidIndex;
		}

		// FNV-1a (64비트)
		[[nodiscard]] constexpr std::size_t HashChars(const char* _str, std::size_t _count) noexcept
		{
			unsigned long long hash = 14695981039346656037ull;
			for (std::size_t i = 0; i < _count; ++i)
			{
				hash ^= static_cast<unsigned char>(_str[i]);
				hash *= 1099511628211ull;
			}
			return static_cast<std::size_t>(hash);
		}
	}

	// ---------------------------------------------------------------- 생성 / 접근

	constexpr StringView::StringView(const char* _str)
		: data(_str)
	{
		DTL_ASSERT(_str != nullptr);

		const std::size_t length = Detail::StringLength(_str);
		DTL_ASSERT(length < InvalidIndex);
		size = static_cast<SizeType>(length);
	}

	constexpr StringView::StringView(const char* _str, SizeType _length)
		: data(_str != nullptr ? _str : ""), size(_length)
	{
		DTL_ASSERT(_str != nullptr || _length == 0);
	}

	constexpr char StringView::operator[](SizeType _index) const
	{
		DTL_ASSERT(_index < size);

		return data[_index];
	}

	// ---------------------------------------------------------------- 부분 문자열

	constexpr StringView StringView::Substring(SizeType _start, SizeType _length) const
	{
		DTL_ASSERT(_start <= size);

		const SizeType remaining = size - _start;
		return StringView(data + _start, _length < remaining ? _length : remaining);
	}

	constexpr StringView StringView::Left(SizeType _count) const
	{
		return Substring(0, _count);
	}

	constexpr StringView StringView::Right(SizeType _count) const
	{
		return Substring(_count < size ? size - _count : 0);
	}

	constexpr StringView StringView::Trim() const
	{
		SizeType first = 0;
		SizeType last = size;

		while (first < last && Detail::IsSpaceAscii(data[first]))
			++first;
		while (last > first && Detail::IsSpaceAscii(data[last - 1]))
			--last;

		return Substring(first, last - first);
	}

	// ---------------------------------------------------------------- 검색

	constexpr StringView::SizeType StringView::Find(StringView _target, SizeType _start) const
	{
		// 뺄셈 전에 범위를 확인한다. SizeType은 부호가 없어서 음수가 되면 아주 큰 값이 된다
		if (_start > size || _target.size > size - _start)
			return InvalidIndex;
		if (_target.size == 0)
			return _start;

		if (std::is_constant_evaluated())
		{
			for (SizeType i = _start; i <= size - _target.size; ++i)
			{
				if (Detail::CompareChars(data + i, _target.data, _target.size) == 0)
					return i;
			}
			return InvalidIndex;
		}

		const char* const last = data + size;
		const char* const found = (_target.size == 1)
			? DreamTL::Find(data + _start, last, _target.data[0])
			: Detail::FindSubstring(data + _start, last, _target.data, _target.size);

		return found == last ? InvalidIndex : static_cast<SizeType>(found - data);
	}

	constexpr StringView::SizeType StringView::FindLast(StringView _target) const
	{
		if (_target.size > size)
			return InvalidIndex;

		for (SizeType i = size - _target.size + 1; i > 0; --i)
		{
			if (Detail::CompareChars(data + i - 1, _target.data, _target.size) == 0)
				return i - 1;
		}
		return InvalidIndex;
	}

	constexpr StringView::SizeType StringView::FindAnyOf(StringView _chars, SizeType _start) const
	{
		return Detail::FindCharFrom(*this, Detail::CharSet(_chars), true, _start);
	}

	constexpr StringView::SizeType StringView::FindNotAnyOf(StringView _chars, SizeType _start) const
	{
		return Detail::FindCharFrom(*this, Detail::CharSet(_chars), false, _start);
	}

	constexpr StringView::SizeType StringView::FindLastAnyOf(StringView _chars) const
	{
		return Detail::FindLastChar(*this, Detail::CharSet(_chars), true);
	}

	constexpr StringView::SizeType StringView::FindLastNotAnyOf(StringView _chars) const
	{
		return Detail::FindLastChar(*this, Detail::CharSet(_chars), false);
	}

	constexpr bool StringView::Contains(StringView _target) const
	{
		return Find(_target) != InvalidIndex;
	}

	constexpr bool StringView::StartsWith(StringView _prefix) const
	{
		return _prefix.size <= size && Left(_prefix.size) == _prefix;
	}

	constexpr bool StringView::EndsWith(StringView _suffix) const
	{
		return _suffix.size <= size && Right(_suffix.size) == _suffix;
	}

	// ---------------------------------------------------------------- 비교

	constexpr int StringView::Compare(StringView _other) const
	{
		const int result = Detail::CompareChars(data, _other.data, size < _other.size ? size : _other.size);
		if (result != 0)
			return result;

		// 겹치는 부분이 같으면 짧은 쪽이 앞
		if (size == _other.size)
			return 0;
		return size < _other.size ? -1 : 1;
	}

	constexpr bool StringView::EqualsIgnoreCase(StringView _other) const
	{
		if (size != _other.size)
			return false;

		for (SizeType i = 0; i < size; ++i)
		{
			if (Detail::ToLowerAscii(data[i]) != Detail::ToLowerAscii(_other.data[i]))
				return false;
		}
		return true;
	}

	constexpr bool StringView::operator==(StringView _other) const
	{
		return size == _other.size && Detail::CompareChars(data, _other.data, size) == 0;
	}

	constexpr std::strong_ordering StringView::operator<=>(StringView _other) const
	{
		return Compare(_other) <=> 0;
	}
}

constexpr std::size_t std::hash<DreamTL::StringView>::operator()(DreamTL::StringView _view) const noexcept
{
	return DreamTL::Detail::HashChars(_view.Data(), _view.Size());
}
