#pragma once
#include <cstddef>
#include <type_traits>
#include <utility>

#include "Core.h"
#include "DefaultAllocator.h"
#include "Utility.h"

namespace DreamTL
{
	// 먼저 넣은 것이 먼저 나오는 큐. 배열 하나를 원형으로 돌려 쓴다 (링 버퍼)
	//
	//   head = 2, size = 3, capacity = 4 일 때
	//   [ E | _ | C | D ]     나오는 순서: C -> D -> E
	//
	// 앞에서 빼도 원소를 당기지 않고 head만 옮기므로 넣기와 빼기가 모두 O(1)
	// capacity는 항상 0 또는 2의 거듭제곱이라 자리 계산을 나머지(%) 대신 비트 연산(&)으로 한다
	//
	// 주의: std::queue와 달리 Enqueue로 버퍼가 커지면 원소의 주소가 바뀐다.
	//       First()로 받은 참조를 쓰는 동안 같은 큐에 넣지 말고, Dequeue로 꺼낸 값을 쓸 것
	template<typename T, typename Allocator = DefaultAllocator>
	class Queue
	{
	public:
		// 타입
		using ElementType = T;
		using AllocatorType = Allocator;
		using SizeType = typename Allocator::SizeType;

	public:
		// 생성 / 소멸
		Queue() = default;
		explicit Queue(const AllocatorType& _allocator) : allocator(_allocator) {}

		Queue(const Queue& _other);                             // 깊은 복사. 원소를 0번 자리부터 펴서 담는다
		Queue(Queue&& _other) noexcept;                         // 포인터만 가져오고 _other는 빈 상태로

		~Queue();

		Queue& operator=(const Queue& _other);
		Queue& operator=(Queue&& _other) noexcept;

		// 원소 접근
		[[nodiscard]] T& First();                               // 다음에 나올 원소. DTL_ASSERT(!IsEmpty())
		[[nodiscard]] const T& First() const;
		[[nodiscard]] T& Last();                                // 마지막에 넣은 원소
		[[nodiscard]] const T& Last() const;

		// 크기 / 용량
		[[nodiscard]] SizeType Size() const noexcept { return size; }
		[[nodiscard]] SizeType Capacity() const noexcept { return capacity; }
		[[nodiscard]] bool     IsEmpty() const noexcept { return size == 0; }

		void Reserve(SizeType _count);                          // _count 이상인 2의 거듭제곱으로 올림
		void Clear() noexcept;                                  // 용량은 유지

		// 추가 (맨 뒤)
		T& Enqueue(const T& _value);
		T& Enqueue(T&& _value);

		template<typename... Args>
		T& Emplace(Args&&... _args);

		// 제거 (맨 앞). 꺼낸 값을 돌려준다. 필요 없으면 받지 않아도 된다
		T Dequeue();

		// 기타
		void Swap(Queue& _other) noexcept;
		[[nodiscard]] const AllocatorType& GetAllocator() const noexcept { return allocator; }

	private:
		// 내부 헬퍼
		[[nodiscard]] SizeType GetSlot(SizeType _order) const noexcept { return (head + _order) & (capacity - 1); }   // 앞에서 _order번째 원소의 실제 자리

		template<typename... Args>
		T& EmplaceSlow(Args&&... _args);                        // 재할당 경로. 새 원소를 먼저 생성

		void MoveElementsTo(T* _newData) noexcept(std::is_nothrow_move_constructible_v<T>);   // 순서대로 펴서 옮기고 원래 것은 파괴

		[[nodiscard]] T* AllocateBuffer(SizeType _capacity);
		void DeallocateBuffer(T* _ptr, SizeType _capacity) noexcept;

		void DestroyAll() noexcept;                             // 소멸자와 Clear에서 공용

	private:
		static constexpr SizeType MinCapacity = 4;

		T* data = nullptr;
		SizeType head = 0;       // 맨 앞 원소의 자리
		SizeType size = 0;
		SizeType capacity = 0;
		DTL_NO_UNIQUE_ADDRESS AllocatorType allocator;
	};
}

#include "Queue.inl"
