#pragma once
#include <cstdint>
#include <cstring>

#include "String.h"

namespace DreamTL
{
	// ---------------------------------------------------------------- 생성 / 소멸

	template<typename Allocator>
	inline BasicString<Allocator>::BasicString(const char* _str)
		: BasicString(StringView(_str))
	{
	}

	template<typename Allocator>
	inline BasicString<Allocator>::BasicString(StringView _view)
	{
		*this = _view;
	}

	template<typename Allocator>
	inline BasicString<Allocator>::BasicString(const char* _str, SizeType _length)
		: BasicString(StringView(_str, _length))
	{
	}

	template<typename Allocator>
	inline BasicString<Allocator>::BasicString(SizeType _count, char _ch)
	{
		Reserve(_count);
		std::memset(Buffer(), _ch, _count);
		SetSize(_count);
	}

	template<typename Allocator>
	inline BasicString<Allocator>::BasicString(const BasicString& _other)
		: allocator(_other.allocator)
	{
		if (_other.IsLocal())
		{
			storage = _other.storage;   // 길이와 상관없이 16바이트를 한 번에 복사하는 것이 가장 빠르다
			size = _other.size;
		}
		else
		{
			*this = StringView(_other);
		}
	}

	template<typename Allocator>
	inline BasicString<Allocator>::BasicString(BasicString&& _other) noexcept
		: storage(_other.storage), size(_other.size), capacity(_other.capacity), allocator(DreamTL::Move(_other.allocator))
	{
		_other.ResetToLocal();
	}

	template<typename Allocator>
	inline BasicString<Allocator>::~BasicString()
	{
		DeallocateBuffer();
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::operator=(const BasicString& _other)
	{
		if (this != &_other)
		{
			if constexpr (std::is_empty_v<Allocator>)
			{
				// 할당자에 상태가 없으면 옮길 것이 없으므로 지금 버퍼를 다시 쓴다
				*this = StringView(_other);
			}
			else
			{
				// Array처럼 할당자까지 복사한다. 옛 버퍼는 이동 대입이 옛 할당자로 해제한다
				BasicString temp(_other);
				*this = DreamTL::Move(temp);
			}
		}
		return *this;
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::operator=(BasicString&& _other) noexcept
	{
		if (this != &_other)
		{
			DeallocateBuffer();

			storage = _other.storage;
			size = _other.size;
			capacity = _other.capacity;
			allocator = DreamTL::Move(_other.allocator);

			_other.ResetToLocal();
		}
		return *this;
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::operator=(StringView _view)
	{
		const SizeType count = _view.Size();

		if (count > capacity)
		{
			char* newData = AllocateBuffer(count);
			std::memcpy(newData, _view.Data(), count);
			AdoptBuffer(newData, count);   // _view가 옛 버퍼를 가리킬 수 있으므로 복사한 뒤에 해제한다
		}
		else
		{
			std::memmove(Buffer(), _view.Data(), count);   // 자기 일부를 대입하면 구간이 겹친다
		}

		SetSize(count);
		return *this;
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::operator=(const char* _str)
	{
		return *this = StringView(_str);
	}

	// ---------------------------------------------------------------- 크기 / 용량

	template<typename Allocator>
	inline void BasicString<Allocator>::Reserve(SizeType _newCapacity)
	{
		if (_newCapacity <= capacity)
			return;

		Reallocate(_newCapacity);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::Resize(SizeType _newSize, char _fill)
	{
		if (_newSize > size)
		{
			if (_newSize > capacity)
			{
				Reallocate(CalculateGrowth(_newSize));
			}
			std::memset(Buffer() + size, _fill, _newSize - size);
		}
		SetSize(_newSize);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::Shrink()
	{
		if (!IsLocal() && size < capacity)
			Reallocate(size);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::Clear() noexcept
	{
		SetSize(0);
	}

	// ---------------------------------------------------------------- 접근

	template<typename Allocator>
	inline char& BasicString<Allocator>::operator[](SizeType _index)
	{
		DTL_ASSERT(_index < size);

		return Buffer()[_index];
	}

	template<typename Allocator>
	inline const char& BasicString<Allocator>::operator[](SizeType _index) const
	{
		DTL_ASSERT(_index < size);

		return Buffer()[_index];
	}

	// ---------------------------------------------------------------- 수정

	// 부른 자리에 펼쳐지면 "_"처럼 길이를 아는 글자는 memmove를 부르지 않고 바로 쓴다. 짧은 문자열에서는 함수 호출이 복사보다 비싸다
	template<typename Allocator>
	DTL_FORCE_INLINE BasicString<Allocator>& BasicString<Allocator>::Append(StringView _view)
	{
		const SizeType count = _view.Size();
		if (count == 0)
			return *this;

		if (count > capacity - size)
		{
			InsertSlow(size, _view);
			return *this;
		}

		// 자기 자신을 붙여도 원본은 size 앞, 목적지는 size 뒤라서 보통은 겹치지 않는다.
		// 다만 _view가 끝의 '\0'까지 포함하면 그 한 칸이 겹치므로 memmove를 쓴다
		// SetSize를 쓰면 글자의 위치(객체 안 / 힙)를 한 번 더 확인하므로 직접 쓴다
		char* const data = Buffer();
		std::memmove(data + size, _view.Data(), count);
		size += count;
		data[size] = '\0';
		return *this;
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::Append(char _ch)
	{
		if (size == capacity)
		{
			Reallocate(CalculateGrowth(size + 1));
		}

		char* const data = Buffer();
		data[size] = _ch;
		++size;
		data[size] = '\0';
		return *this;
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::operator+=(StringView _view)
	{
		return Append(_view);
	}

	template<typename Allocator>
	inline BasicString<Allocator>& BasicString<Allocator>::operator+=(char _ch)
	{
		return Append(_ch);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::Insert(SizeType _index, StringView _view)
	{
		DTL_ASSERT(_index <= size);

		const SizeType count = _view.Size();
		if (count == 0)
			return;

		if (count > capacity - size)
		{
			InsertSlow(_index, _view);
			return;
		}

		char* const data = Buffer();
		const bool isInside = PointsInside(_view);   // 옮기기 전의 위치로 판단해야 한다
		char* const gap = data + _index;
		std::memmove(gap + count, gap, size - _index + 1);   // 끝의 '\0'까지 옮긴다

		if (!isInside)
		{
			std::memcpy(gap, _view.Data(), count);
		}
		else
		{
			// 자기 일부를 끼워 넣는 경우. 원본 중 _index 앞부분은 제자리에 있고, 뒷부분은 방금 count만큼 밀려났다
			const SizeType offset = static_cast<SizeType>(_view.Data() - data);
			SizeType headCount = 0;
			if (offset < _index)
			{
				headCount = (count < _index - offset) ? count : _index - offset;
			}

			std::memcpy(gap, data + offset, headCount);
			std::memcpy(gap + headCount, data + offset + headCount + count, count - headCount);
		}
		size += count;
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::RemoveAt(SizeType _index, SizeType _count)
	{
		DTL_ASSERT(_index < size);

		const SizeType remaining = size - _index;
		const SizeType count = (_count < remaining) ? _count : remaining;
		char* const data = Buffer();

		std::memmove(data + _index, data + _index + count, remaining - count);
		SetSize(size - count);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::Replace(StringView _from, StringView _to)
	{
		DTL_ASSERT(!_from.IsEmpty());
		if (_from.IsEmpty())
			return;   // 빈 문자열은 모든 위치에서 찾아지므로 아래 반복이 끝나지 않는다

		const SizeType firstMatch = Find(_from);
		if (firstMatch == InvalidIndex)
			return;

		// 길어지지 않으면 할당 없이 앞에서부터 당겨 쓸 수 있다. 단, 인자가 이 버퍼 안을 가리키면 도중에 내용이 바뀐다
		if (_to.Size() <= _from.Size() && !PointsInside(_from) && !PointsInside(_to))
			ReplaceInPlace(firstMatch, _from, _to);
		else
			ReplaceSlow(firstMatch, _from, _to);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::ToLower()
	{
		char* const data = Buffer();
		for (SizeType i = 0; i < size; ++i)
		{
			data[i] = Detail::ToLowerAscii(data[i]);
		}
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::ToUpper()
	{
		char* const data = Buffer();
		for (SizeType i = 0; i < size; ++i)
		{
			data[i] = Detail::ToUpperAscii(data[i]);
		}
	}

	// ---------------------------------------------------------------- 읽기 전용

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::Find(StringView _target, SizeType _start) const
	{
		return StringView(*this).Find(_target, _start);
	}

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::FindLast(StringView _target) const
	{
		return StringView(*this).FindLast(_target);
	}

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::FindAnyOf(StringView _chars, SizeType _start) const
	{
		return StringView(*this).FindAnyOf(_chars, _start);
	}

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::FindNotAnyOf(StringView _chars, SizeType _start) const
	{
		return StringView(*this).FindNotAnyOf(_chars, _start);
	}

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::FindLastAnyOf(StringView _chars) const
	{
		return StringView(*this).FindLastAnyOf(_chars);
	}

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::FindLastNotAnyOf(StringView _chars) const
	{
		return StringView(*this).FindLastNotAnyOf(_chars);
	}

	template<typename Allocator>
	inline bool BasicString<Allocator>::Contains(StringView _target) const
	{
		return StringView(*this).Contains(_target);
	}

	template<typename Allocator>
	inline bool BasicString<Allocator>::StartsWith(StringView _prefix) const
	{
		return StringView(*this).StartsWith(_prefix);
	}

	template<typename Allocator>
	inline bool BasicString<Allocator>::EndsWith(StringView _suffix) const
	{
		return StringView(*this).EndsWith(_suffix);
	}

	template<typename Allocator>
	inline StringView BasicString<Allocator>::Substring(SizeType _start, SizeType _length) const
	{
		return StringView(*this).Substring(_start, _length);
	}

	template<typename Allocator>
	inline bool BasicString<Allocator>::operator==(StringView _other) const
	{
		return StringView(*this) == _other;
	}

	template<typename Allocator>
	inline std::strong_ordering BasicString<Allocator>::operator<=>(StringView _other) const
	{
		return StringView(*this) <=> _other;
	}

	template<typename Allocator>
	template<typename OtherAllocator>
	inline bool BasicString<Allocator>::operator==(const BasicString<OtherAllocator>& _other) const
	{
		return StringView(*this) == StringView(_other);
	}

	template<typename Allocator>
	template<typename OtherAllocator>
	inline std::strong_ordering BasicString<Allocator>::operator<=>(const BasicString<OtherAllocator>& _other) const
	{
		return StringView(*this) <=> StringView(_other);
	}

	// ---------------------------------------------------------------- 내부 헬퍼

	template<typename Allocator>
	inline void BasicString<Allocator>::InsertSlow(SizeType _index, StringView _view)
	{
		const SizeType count = _view.Size();
		DTL_ASSERT(count <= MaxCapacity - size);

		const SizeType newSize = size + count;
		const SizeType newCapacity = CalculateGrowth(newSize);
		char* newData = AllocateBuffer(newCapacity);

		const char* const data = Buffer();
		std::memcpy(newData, data, _index);
		std::memcpy(newData + _index + count, data + _index, size - _index);
		std::memcpy(newData + _index, _view.Data(), count);

		AdoptBuffer(newData, newCapacity);
		SetSize(newSize);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::ReplaceInPlace(SizeType _firstMatch, StringView _from, StringView _to) noexcept
	{
		// 쓰는 위치는 읽는 위치를 앞지르지 않으므로 아직 읽지 않은 부분은 원래 내용 그대로다
		char* const data = Buffer();
		SizeType read = _firstMatch;
		SizeType write = _firstMatch;

		for (SizeType match = _firstMatch; match != InvalidIndex; match = Find(_from, read))
		{
			std::memmove(data + write, data + read, match - read);
			write += match - read;
			std::memcpy(data + write, _to.Data(), _to.Size());
			write += _to.Size();
			read = match + _from.Size();
		}

		std::memmove(data + write, data + read, size - read);
		SetSize(write + size - read);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::ReplaceSlow(SizeType _firstMatch, StringView _from, StringView _to)
	{
		// 먼저 개수를 세어 할당을 한 번만 한다
		SizeType matchCount = 0;
		for (SizeType match = _firstMatch; match != InvalidIndex; match = Find(_from, match + _from.Size()))
		{
			++matchCount;
		}

		// 곱이 SizeType을 넘을 수 있어서 64비트로 계산한다
		const unsigned long long required = size - static_cast<unsigned long long>(matchCount) * _from.Size()
			+ static_cast<unsigned long long>(matchCount) * _to.Size();
		DTL_ASSERT(required <= MaxCapacity);

		// 옛 버퍼는 끝까지 그대로 두므로 _from과 _to가 그 안을 가리켜도 안전하다
		const SizeType newSize = static_cast<SizeType>(required);
		const SizeType newCapacity = (newSize < capacity) ? capacity : newSize;   // Reserve해 둔 용량은 줄이지 않는다

		// 결과도 객체 안에 들어가면 할당하지 않고 스택에서 만든 뒤 옮긴다
		const bool fitsLocal = (newCapacity == LocalCapacity);
		Storage temp;
		char* newData = fitsLocal ? temp.local : AllocateBuffer(newCapacity);

		const char* const data = Buffer();
		SizeType read = 0;
		char* write = newData;
		for (SizeType match = _firstMatch; match != InvalidIndex; match = Find(_from, read))
		{
			std::memcpy(write, data + read, match - read);
			write += match - read;
			std::memcpy(write, _to.Data(), _to.Size());
			write += _to.Size();
			read = match + _from.Size();
		}
		std::memcpy(write, data + read, size - read);

		if (fitsLocal)
			std::memcpy(storage.local, temp.local, newSize);
		else
			AdoptBuffer(newData, newCapacity);
		SetSize(newSize);
	}

	template<typename Allocator>
	inline typename BasicString<Allocator>::SizeType BasicString<Allocator>::CalculateGrowth(SizeType _required) const
	{
		DTL_ASSERT(_required <= MaxCapacity);

		if (capacity > MaxCapacity - capacity / 2)
		{
			return MaxCapacity;
		}

		const SizeType geometric = capacity + capacity / 2;
		return (geometric < _required) ? _required : geometric;
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::Reallocate(SizeType _newCapacity)
	{
		DTL_ASSERT(_newCapacity >= size);

		if (_newCapacity <= LocalCapacity)
		{
			if (!IsLocal())
			{
				// local에 쓰면 같은 자리의 heap 포인터가 덮이므로 먼저 빼 둔다
				char* const oldData = storage.heap;
				const SizeType oldCapacity = capacity;
				std::memcpy(storage.local, oldData, size);
				allocator.Deallocate(oldData, static_cast<std::size_t>(oldCapacity) + 1, alignof(char));
				capacity = LocalCapacity;
				SetSize(size);
			}
			return;
		}

		char* newData = AllocateBuffer(_newCapacity);
		if (IsLocal())
			std::memcpy(newData, storage.local, sizeof(storage.local));   // 크기가 고정이면 memcpy가 함수 호출 없이 끝난다
		else
			std::memcpy(newData, storage.heap, size);

		AdoptBuffer(newData, _newCapacity);
		SetSize(size);
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::SetSize(SizeType _newSize) noexcept
	{
		size = _newSize;
		Buffer()[_newSize] = '\0';
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::AdoptBuffer(char* _newData, SizeType _newCapacity) noexcept
	{
		DTL_ASSERT(_newCapacity > LocalCapacity);

		DeallocateBuffer();
		storage.heap = _newData;
		capacity = _newCapacity;
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::ResetToLocal() noexcept
	{
		storage.local[0] = '\0';
		size = 0;
		capacity = LocalCapacity;
	}

	template<typename Allocator>
	inline char* BasicString<Allocator>::AllocateBuffer(SizeType _capacity)
	{
		DTL_ASSERT(_capacity <= MaxCapacity);

		return static_cast<char*>(allocator.Allocate(static_cast<std::size_t>(_capacity) + 1, alignof(char)));
	}

	template<typename Allocator>
	inline void BasicString<Allocator>::DeallocateBuffer() noexcept
	{
		if (!IsLocal())
		{
			allocator.Deallocate(storage.heap, static_cast<std::size_t>(capacity) + 1, alignof(char));
		}
	}

	template<typename Allocator>
	inline bool BasicString<Allocator>::PointsInside(StringView _view) const noexcept
	{
		// 서로 다른 버퍼의 포인터끼리 < 로 비교하는 것은 표준이 보장하지 않으므로 정수로 바꿔 비교한다
		const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(Buffer());
		const std::uintptr_t view = reinterpret_cast<std::uintptr_t>(_view.Data());
		return view >= begin && view <= begin + capacity;
	}

	// ---------------------------------------------------------------- 결합

	namespace Detail
	{
		// '\0'까지 16의 배수가 되도록 올린다. 힙은 어차피 16바이트 단위로 내주므로 메모리는 그대로고, a + b + c에서 이어 쓸 자리가 생긴다
		template<typename SizeType>
		[[nodiscard]] constexpr SizeType RoundUpCapacity(SizeType _capacity) noexcept
		{
			return _capacity | 15;
		}
	}

	template<typename A>
	inline BasicString<A> operator+(const BasicString<A>& _lhs, StringView _rhs)
	{
		BasicString<A> result(_lhs.GetAllocator());
		result.Reserve(Detail::RoundUpCapacity(_lhs.Size() + _rhs.Size()));
		result.Append(_lhs).Append(_rhs);
		return result;
	}

	template<typename A>
	inline BasicString<A> operator+(StringView _lhs, const BasicString<A>& _rhs)
	{
		BasicString<A> result(_rhs.GetAllocator());
		result.Reserve(Detail::RoundUpCapacity(_lhs.Size() + _rhs.Size()));
		result.Append(_lhs).Append(_rhs);
		return result;
	}

	template<typename A>
	inline BasicString<A> operator+(const BasicString<A>& _lhs, const BasicString<A>& _rhs)
	{
		return _lhs + StringView(_rhs);
	}

	template<typename A>
	inline BasicString<A> operator+(BasicString<A>&& _lhs, StringView _rhs)
	{
		return DreamTL::Move(_lhs.Append(_rhs));
	}

	template<typename A>
	inline BasicString<A> operator+(BasicString<A>&& _lhs, const BasicString<A>& _rhs)
	{
		return DreamTL::Move(_lhs.Append(_rhs));
	}

	template<typename A>
	inline BasicString<A> operator+(StringView _lhs, BasicString<A>&& _rhs)
	{
		_rhs.Insert(0, _lhs);
		return DreamTL::Move(_rhs);
	}

	template<typename A>
	inline BasicString<A> operator+(BasicString<A>&& _lhs, BasicString<A>&& _rhs)
	{
		return DreamTL::Move(_lhs.Append(_rhs));
	}

	template<typename A>
	inline BasicString<A> operator+(const BasicString<A>& _lhs, BasicString<A>&& _rhs)
	{
		return _lhs + StringView(_rhs);
	}
}

template<typename Allocator>
inline std::size_t std::hash<DreamTL::BasicString<Allocator>>::operator()(const DreamTL::BasicString<Allocator>& _string) const noexcept
{
	return std::hash<DreamTL::StringView>{}(_string);
}
