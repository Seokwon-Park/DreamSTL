#pragma once
#include <compare>
#include <cstddef>
#include <functional>    // std::hash
#include <type_traits>

#include "Core.h"
#include "DefaultAllocator.h"
#include "ReverseIterator.h"
#include "StringView.h"
#include "Utility.h"

namespace DreamTL
{
	// 문자열을 소유하는 컨테이너. 버퍼는 항상 '\0'으로 끝난다.
	// 15자까지는 할당하지 않고 객체 안에 저장한다. 그래서 짧은 문자열은 이동하면 글자의 주소가 바뀐다.
	// StringView를 받는 수정 함수는 모두 자기 자신의 일부를 넘겨도 안전하다.
	template<typename Allocator = DefaultAllocator>
	class BasicString
	{
	public:
		using AllocatorType = Allocator;
		using SizeType = typename Allocator::SizeType;
		static constexpr SizeType InvalidIndex = StringView::InvalidIndex;

		// 다르면 StringView로 바꿀 때 길이가 잘리거나 InvalidIndex가 서로 달라진다
		static_assert(std::is_same_v<SizeType, StringView::SizeType>, "할당자의 SizeType이 StringView::SizeType과 같아야 한다");

		// ───────────── 생성 / 소멸 ─────────────
		BasicString() = default;
		explicit BasicString(const AllocatorType& _allocator) : allocator(_allocator) {}
		BasicString(const char* _str);
		BasicString(StringView _view);
		BasicString(const char* _str, SizeType _length);
		BasicString(SizeType _count, char _ch);

		BasicString(const BasicString& _other);
		BasicString(BasicString&& _other) noexcept;               // 할당하지 않는다. _other는 빈 상태로
		~BasicString();

		BasicString& operator=(const BasicString& _other);
		BasicString& operator=(BasicString&& _other) noexcept;
		BasicString& operator=(StringView _view);
		BasicString& operator=(const char* _str);                 // 없으면 s = "abc"가 StringView와 BasicString 사이에서 모호함
		BasicString& operator=(std::nullptr_t) = delete;          // s = nullptr, s = {}가 위 함수로 가지 않도록

		// ───────────── 변환 ─────────────
		[[nodiscard]] const char* CStr() const noexcept { return Buffer(); }   // 항상 '\0' 종료, 비어도 ""
		[[nodiscard]] char* Data() noexcept { return Buffer(); }
		[[nodiscard]] operator StringView() const noexcept { return StringView(CStr(), size); }   // 암시적 변환 → StringView 함수에 바로 전달

		// ───────────── 크기 / 용량 ─────────────
		[[nodiscard]] SizeType Size() const noexcept { return size; }             // 바이트 수 ('\0' 제외)
		[[nodiscard]] SizeType Capacity() const noexcept { return capacity; }     // '\0' 칸 제외한 용량. 최소 15
		[[nodiscard]] bool     IsEmpty() const noexcept { return size == 0; }

		void Reserve(SizeType _newCapacity);
		void Resize(SizeType _newSize, char _fill = '\0');
		void Shrink();
		void Clear() noexcept;                                    // 메모리 유지, 첫 칸에 '\0'

		// ───────────── 접근 ─────────────
		[[nodiscard]] char& operator[](SizeType _index);          // DTL_ASSERT(_index < size)
		[[nodiscard]] const char& operator[](SizeType _index) const;
		[[nodiscard]] char* begin() noexcept { return Buffer(); }
		[[nodiscard]] char* end() noexcept { return Buffer() + size; }
		[[nodiscard]] const char* begin() const noexcept { return Buffer(); }
		[[nodiscard]] const char* end() const noexcept { return Buffer() + size; }

		[[nodiscard]] ReverseIterator<char*> rbegin() noexcept { return ReverseIterator<char*>(end()); }
		[[nodiscard]] ReverseIterator<char*> rend() noexcept { return ReverseIterator<char*>(begin()); }
		[[nodiscard]] ReverseIterator<const char*> rbegin() const noexcept { return ReverseIterator<const char*>(end()); }
		[[nodiscard]] ReverseIterator<const char*> rend() const noexcept { return ReverseIterator<const char*>(begin()); }

		// ───────────── 수정 ─────────────
		BasicString& Append(StringView _view);                    // 핵심 함수
		BasicString& Append(char _ch);
		BasicString& operator+=(StringView _view);
		BasicString& operator+=(char _ch);

		void Insert(SizeType _index, StringView _view);           // DTL_ASSERT(_index <= size)
		void RemoveAt(SizeType _index, SizeType _count = 1);      // DTL_ASSERT(_index < size). _count가 끝을 넘으면 끝까지만
		void Replace(StringView _from, StringView _to);           // 모두 교체. DTL_ASSERT(!_from.IsEmpty())

		void ToLower();                                           // ASCII만
		void ToUpper();

		// ───────────── 읽기 전용: StringView에 위임 ─────────────
		[[nodiscard]] SizeType   Find(StringView _target, SizeType _start = 0) const;
		[[nodiscard]] SizeType   FindLast(StringView _target) const;
		[[nodiscard]] SizeType   FindAnyOf(StringView _chars, SizeType _start = 0) const;
		[[nodiscard]] SizeType   FindNotAnyOf(StringView _chars, SizeType _start = 0) const;
		[[nodiscard]] SizeType   FindLastAnyOf(StringView _chars) const;
		[[nodiscard]] SizeType   FindLastNotAnyOf(StringView _chars) const;
		[[nodiscard]] bool       Contains(StringView _target) const;
		[[nodiscard]] bool       StartsWith(StringView _prefix) const;
		[[nodiscard]] bool       EndsWith(StringView _suffix) const;
		[[nodiscard]] StringView Substring(SizeType _start, SizeType _length = InvalidIndex) const;   // 이 String을 수정하면 무효

		[[nodiscard]] bool operator==(StringView _other) const;
		[[nodiscard]] std::strong_ordering operator<=>(StringView _other) const;

		// String끼리의 비교. C++20은 a == b를 b == a로도 해석해 보는데, 위 함수만 있으면
		// 어느 쪽을 StringView로 바꿔야 할지 모호해진다
		template<typename OtherAllocator>
		[[nodiscard]] bool operator==(const BasicString<OtherAllocator>& _other) const;
		template<typename OtherAllocator>
		[[nodiscard]] std::strong_ordering operator<=>(const BasicString<OtherAllocator>& _other) const;

		[[nodiscard]] const AllocatorType& GetAllocator() const noexcept { return allocator; }

	private:
		void InsertSlow(SizeType _index, StringView _view);       // 재할당 경로. 옛 버퍼는 _view를 복사한 뒤에 해제
		void ReplaceInPlace(SizeType _firstMatch, StringView _from, StringView _to) noexcept;
		void ReplaceSlow(SizeType _firstMatch, StringView _from, StringView _to);

		[[nodiscard]] SizeType CalculateGrowth(SizeType _required) const;
		void Reallocate(SizeType _newCapacity);                   // LocalCapacity 이하면 객체 안으로, 아니면 _newCapacity + 1 바이트 할당
		void SetSize(SizeType _newSize) noexcept;                 // size 변경 + 끝에 '\0' 기록
		void AdoptBuffer(char* _newData, SizeType _newCapacity) noexcept;   // 옛 버퍼를 해제하고 새 버퍼로 교체

		[[nodiscard]] bool IsLocal() const noexcept { return capacity == LocalCapacity; }   // 글자가 객체 안에 있는지
		[[nodiscard]] char* Buffer() noexcept { return IsLocal() ? storage.local : storage.heap; }
		[[nodiscard]] const char* Buffer() const noexcept { return IsLocal() ? storage.local : storage.heap; }
		void ResetToLocal() noexcept;                             // 해제하지 않고 빈 문자열로 만든다

		[[nodiscard]] char* AllocateBuffer(SizeType _capacity);
		void DeallocateBuffer() noexcept;                         // 힙에 있을 때만 해제

		[[nodiscard]] bool PointsInside(StringView _view) const noexcept;   // _view가 이 문자열의 버퍼를 가리키는지

	private:
		static constexpr SizeType MaxCapacity = InvalidIndex - 1;
		static constexpr SizeType LocalCapacity = 15;

		// 객체 안을 가리키는 포인터를 두지 않으므로 통째로 복사해서 옮길 수 있다
		union Storage
		{
			char  local[LocalCapacity + 1];
			char* heap;
		};

		Storage  storage = { "" };             // 짧으면 글자, 길면 힙 포인터
		SizeType size = 0;
		SizeType capacity = LocalCapacity;     // LocalCapacity면 local, 더 크면 heap. 더 작아지는 일은 없다
		DTL_NO_UNIQUE_ADDRESS AllocatorType allocator;
	};

	using String = BasicString<>;

	static_assert(sizeof(String) == 16 + sizeof(String::SizeType) * 2);   // 할당자가 공간을 차지하지 않는지 확인

	// 결합: 반환값에서 새 String이 만들어짐. 할당자는 왼쪽 String의 것을 쓴다 (왼쪽이 StringView면 오른쪽)
	template<typename A> [[nodiscard]] BasicString<A> operator+(const BasicString<A>& _lhs, StringView _rhs);
	template<typename A> [[nodiscard]] BasicString<A> operator+(StringView _lhs, const BasicString<A>& _rhs);
	template<typename A> [[nodiscard]] BasicString<A> operator+(const BasicString<A>& _lhs, const BasicString<A>& _rhs);   // 위 둘 사이의 모호함 해결

	// 한쪽이 곧 사라질 String이면 새로 만들지 않고 그 버퍼에 이어 쓴다. a + "_" + b + ".png"에서 두 번째 +부터 여기로 온다
	template<typename A> [[nodiscard]] BasicString<A> operator+(BasicString<A>&& _lhs, StringView _rhs);
	template<typename A> [[nodiscard]] BasicString<A> operator+(BasicString<A>&& _lhs, const BasicString<A>& _rhs);
	template<typename A> [[nodiscard]] BasicString<A> operator+(StringView _lhs, BasicString<A>&& _rhs);
	template<typename A> [[nodiscard]] BasicString<A> operator+(BasicString<A>&& _lhs, BasicString<A>&& _rhs);        // 아래 둘은 모호함 해결
	template<typename A> [[nodiscard]] BasicString<A> operator+(const BasicString<A>& _lhs, BasicString<A>&& _rhs);   // 할당자는 왼쪽 것을 쓰므로 새로 만든다
}

// StringView의 해시를 그대로 쓴다. 내용이 같은 String과 StringView의 해시가 같아야 하기 때문
template<typename Allocator>
struct std::hash<DreamTL::BasicString<Allocator>>
{
	[[nodiscard]] std::size_t operator()(const DreamTL::BasicString<Allocator>& _string) const noexcept;
};

#include "String.inl"
