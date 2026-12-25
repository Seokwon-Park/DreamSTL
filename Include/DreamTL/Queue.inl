#pragma once
#include <bit>
#include <cstring>
#include <limits>
#include <new>

#include "Queue.h"

namespace DreamTL
{
	// ---------------------------------------------------------------- 생성 / 소멸

	template<typename T, typename Allocator>
	inline Queue<T, Allocator>::Queue(const Queue& _other)
		: allocator(_other.allocator)
	{
		if (_other.size == 0) return;

		Reserve(_other.size);
		for (SizeType i = 0; i < _other.size; ++i)
		{
			new (&data[i]) T(_other.data[_other.GetSlot(i)]);
			++size;
		}
	}

	template<typename T, typename Allocator>
	inline Queue<T, Allocator>::Queue(Queue&& _other) noexcept
		: data(std::exchange(_other.data, nullptr))
		, head(std::exchange(_other.head, 0))
		, size(std::exchange(_other.size, 0))
		, capacity(std::exchange(_other.capacity, 0))
		, allocator(DreamTL::Move(_other.allocator))
	{
	}

	template<typename T, typename Allocator>
	inline Queue<T, Allocator>::~Queue()
	{
		DestroyAll();
		DeallocateBuffer(data, capacity);
	}

	template<typename T, typename Allocator>
	inline Queue<T, Allocator>& Queue<T, Allocator>::operator=(const Queue& _other)
	{
		if (this != &_other)
		{
			Queue temp(_other);
			Swap(temp);
		}
		return *this;
	}

	template<typename T, typename Allocator>
	inline Queue<T, Allocator>& Queue<T, Allocator>::operator=(Queue&& _other) noexcept
	{
		if (this != &_other)
		{
			// 원래 있던 원소는 temp와 함께 사라진다
			Queue temp(DreamTL::Move(_other));
			Swap(temp);
		}
		return *this;
	}

	// ---------------------------------------------------------------- 원소 접근

	template<typename T, typename Allocator>
	inline T& Queue<T, Allocator>::First()
	{
		DTL_ASSERT(!IsEmpty());
		return data[head];
	}

	template<typename T, typename Allocator>
	inline const T& Queue<T, Allocator>::First() const
	{
		DTL_ASSERT(!IsEmpty());
		return data[head];
	}

	template<typename T, typename Allocator>
	inline T& Queue<T, Allocator>::Last()
	{
		DTL_ASSERT(!IsEmpty());
		return data[GetSlot(size - 1)];
	}

	template<typename T, typename Allocator>
	inline const T& Queue<T, Allocator>::Last() const
	{
		DTL_ASSERT(!IsEmpty());
		return data[GetSlot(size - 1)];
	}

	// ---------------------------------------------------------------- 크기 / 용량

	template<typename T, typename Allocator>
	inline void Queue<T, Allocator>::Reserve(SizeType _count)
	{
		if (_count <= capacity) return;

		// SizeType으로 나타낼 수 있는 가장 큰 2의 거듭제곱까지만
		DTL_ASSERT(_count <= std::numeric_limits<SizeType>::max() / 2 + 1);

		const SizeType newCapacity = std::bit_ceil(_count < MinCapacity ? MinCapacity : _count);
		T* newData = AllocateBuffer(newCapacity);
		MoveElementsTo(newData);
		DeallocateBuffer(data, capacity);

		data = newData;
		head = 0;
		capacity = newCapacity;
	}

	template<typename T, typename Allocator>
	inline void Queue<T, Allocator>::Clear() noexcept
	{
		DestroyAll();
	}

	// ---------------------------------------------------------------- 추가

	template<typename T, typename Allocator>
	inline T& Queue<T, Allocator>::Enqueue(const T& _value)
	{
		return Emplace(_value);
	}

	template<typename T, typename Allocator>
	inline T& Queue<T, Allocator>::Enqueue(T&& _value)
	{
		return Emplace(DreamTL::Move(_value));
	}

	template<typename T, typename Allocator>
	template<typename... Args>
	inline T& Queue<T, Allocator>::Emplace(Args&&... _args)
	{
		if (size == capacity) return EmplaceSlow(DreamTL::Forward<Args>(_args)...);

		T* element = new (&data[GetSlot(size)]) T(DreamTL::Forward<Args>(_args)...);
		++size;
		return *element;
	}

	template<typename T, typename Allocator>
	template<typename... Args>
	inline T& Queue<T, Allocator>::EmplaceSlow(Args&&... _args)
	{
		DTL_ASSERT(capacity <= std::numeric_limits<SizeType>::max() / 4 + 1);
		const SizeType newCapacity = capacity == 0 ? MinCapacity : capacity * 2;
		T* newData = AllocateBuffer(newCapacity);

		// _args가 이 큐의 원소를 가리킬 수 있으므로(q.Enqueue(q.First())), 옛 원소를 옮기기 전에 새 원소부터 만든다
		T* element = new (&newData[size]) T(DreamTL::Forward<Args>(_args)...);

		MoveElementsTo(newData);
		DeallocateBuffer(data, capacity);

		data = newData;
		head = 0;
		capacity = newCapacity;
		++size;
		return *element;
	}

	// ---------------------------------------------------------------- 제거

	template<typename T, typename Allocator>
	inline T Queue<T, Allocator>::Dequeue()
	{
		DTL_ASSERT(!IsEmpty());

		T& front = data[head];
		T value(DreamTL::Move(front));
		front.~T();

		head = GetSlot(1);
		--size;
		return value;
	}

	// ---------------------------------------------------------------- 기타

	template<typename T, typename Allocator>
	inline void Queue<T, Allocator>::Swap(Queue& _other) noexcept
	{
		DreamTL::Swap(data, _other.data);
		DreamTL::Swap(head, _other.head);
		DreamTL::Swap(size, _other.size);
		DreamTL::Swap(capacity, _other.capacity);
		DreamTL::Swap(allocator, _other.allocator);
	}

	// ---------------------------------------------------------------- 내부 헬퍼

	template<typename T, typename Allocator>
	inline void Queue<T, Allocator>::MoveElementsTo(T* _newData) noexcept(std::is_nothrow_move_constructible_v<T>)
	{
		if (size == 0) return;

		if constexpr (std::is_trivially_copyable_v<T>)
		{
			// 끝에서 접힌 경우 두 덩어리로 나눠 복사: [head, 버퍼 끝) + [0, 나머지)
			const SizeType untilEnd = capacity - head;
			const SizeType firstCount = size < untilEnd ? size : untilEnd;
			std::memcpy(static_cast<void*>(_newData), data + head, sizeof(T) * firstCount);
			std::memcpy(static_cast<void*>(_newData + firstCount), data, sizeof(T) * (size - firstCount));
		}
		else
		{
			for (SizeType i = 0; i < size; ++i)
			{
				T& element = data[GetSlot(i)];
				new (&_newData[i]) T(DreamTL::Move(element));
				element.~T();
			}
		}
	}

	template<typename T, typename Allocator>
	inline T* Queue<T, Allocator>::AllocateBuffer(SizeType _capacity)
	{
		return static_cast<T*>(allocator.Allocate(sizeof(T) * static_cast<std::size_t>(_capacity), alignof(T)));
	}

	template<typename T, typename Allocator>
	inline void Queue<T, Allocator>::DeallocateBuffer(T* _ptr, SizeType _capacity) noexcept
	{
		if (_ptr == nullptr) return;
		allocator.Deallocate(_ptr, sizeof(T) * static_cast<std::size_t>(_capacity), alignof(T));
	}

	template<typename T, typename Allocator>
	inline void Queue<T, Allocator>::DestroyAll() noexcept
	{
		if constexpr (!std::is_trivially_destructible_v<T>)
		{
			for (SizeType i = 0; i < size; ++i)
			{
				data[GetSlot(i)].~T();
			}
		}
		head = 0;
		size = 0;
	}
}
