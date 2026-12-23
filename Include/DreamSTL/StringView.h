#pragma once
#include <compare>
#include <cstddef>
#include <functional>    // std::hash
#include <limits>

#include "Core.h"
#include "ReverseIterator.h"

namespace DreamSTL
{
	// 다른 곳에 있는 문자열을 가리키기만 하는 읽기 전용 뷰. 소유하지 않으므로 원본보다 오래 살면 안 된다.
	class StringView
	{
	public:
		using SizeType = unsigned int;
		static constexpr SizeType InvalidIndex = std::numeric_limits<SizeType>::max();

		constexpr StringView() = default;
		constexpr StringView(const char* _str);                      // strlen으로 길이 계산. nullptr은 안 됨
		constexpr StringView(const char* _str, SizeType _length);    // (nullptr, 0)은 빈 문자열로 취급

		[[nodiscard]] constexpr const char* Data() const noexcept { return data; }   // '\0' 종료가 보장되지 않음!
		[[nodiscard]] constexpr SizeType    Size() const noexcept { return size; }
		[[nodiscard]] constexpr bool        IsEmpty() const noexcept { return size == 0; }
		[[nodiscard]] constexpr char        operator[](SizeType _index) const;       // DS_ASSERT(_index < size)

		[[nodiscard]] constexpr const char* begin() const noexcept { return data; }
		[[nodiscard]] constexpr const char* end() const noexcept { return data + size; }

		[[nodiscard]] constexpr ReverseIterator<const char*> rbegin() const noexcept { return ReverseIterator<const char*>(end()); }
		[[nodiscard]] constexpr ReverseIterator<const char*> rend() const noexcept { return ReverseIterator<const char*>(begin()); }

		// 부분 문자열: 복사 없이 범위만 좁힘. 길이가 끝을 넘으면 끝까지만
		[[nodiscard]] constexpr StringView Substring(SizeType _start, SizeType _length = InvalidIndex) const;   // DS_ASSERT(_start <= size)
		[[nodiscard]] constexpr StringView Left(SizeType _count) const;
		[[nodiscard]] constexpr StringView Right(SizeType _count) const;
		[[nodiscard]] constexpr StringView Trim() const;              // 앞뒤 공백 제거 (ASCII 공백만)

		// 검색. 없으면 InvalidIndex. 빈 문자열은 어디에나 있는 것으로 본다
		[[nodiscard]] constexpr SizeType Find(StringView _target, SizeType _start = 0) const;
		[[nodiscard]] constexpr SizeType FindLast(StringView _target) const;

		// _chars에 든 글자 중 하나라도 찾기. Not이 붙으면 _chars에 없는 글자를 찾는다. 바이트 단위라서 _chars에는 ASCII만 넣을 것
		[[nodiscard]] constexpr SizeType FindAnyOf(StringView _chars, SizeType _start = 0) const;
		[[nodiscard]] constexpr SizeType FindNotAnyOf(StringView _chars, SizeType _start = 0) const;
		[[nodiscard]] constexpr SizeType FindLastAnyOf(StringView _chars) const;
		[[nodiscard]] constexpr SizeType FindLastNotAnyOf(StringView _chars) const;

		[[nodiscard]] constexpr bool     Contains(StringView _target) const;
		[[nodiscard]] constexpr bool     StartsWith(StringView _prefix) const;
		[[nodiscard]] constexpr bool     EndsWith(StringView _suffix) const;

		// 비교
		[[nodiscard]] constexpr int  Compare(StringView _other) const;           // <0, 0, >0
		[[nodiscard]] constexpr bool EqualsIgnoreCase(StringView _other) const;  // ASCII만
		[[nodiscard]] constexpr bool operator==(StringView _other) const;
		[[nodiscard]] constexpr std::strong_ordering operator<=>(StringView _other) const;   // 정렬용

	private:
		const char* data = "";     // nullptr 대신 빈 리터럴. Data()를 안전하게
		SizeType    size = 0;
	};
}

// HashMap 키로 쓰기 위한 해시. 내용이 같으면 String의 해시와도 같다
template<>
struct std::hash<DreamSTL::StringView>
{
	[[nodiscard]] constexpr std::size_t operator()(DreamSTL::StringView _view) const noexcept;
};

#include "StringView.inl"
