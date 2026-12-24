#pragma once
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <utility>

#include "Core.h"
#include "DefaultAllocator.h"
#include "ListIterator.h"
#include "ReverseIterator.h"
#include "Utility.h"

namespace DreamSTL
{
	template<typename T, typename Allocator = DefaultAllocator>
	class List
	{
	public:
		// 타입
		using ElementType = T;
		using AllocatorType = Allocator;
		using SizeType = typename Allocator::SizeType;

		using Iterator = ListIterator<T>;
		using ConstIterator = ListIterator<const T>;
		using ReverseIterator = DreamSTL::ReverseIterator<Iterator>;
		using ConstReverseIterator = DreamSTL::ReverseIterator<ConstIterator>;

	public:
		// 생성 / 소멸
		List() noexcept = default;
		explicit List(const AllocatorType& _allocator) : allocator(_allocator) {};
		List(SizeType _count, const T& _value);
		List(std::initializer_list<T> _list);

		List(const List& _other);
		List(List&& _other) noexcept;        // 주의: 센티넬 주소가 바뀌므로 앞뒤 노드의 링크를 고쳐야 함

		~List();

		List& operator=(const List& _other);
		List& operator=(List&& _other) noexcept;
		List& operator=(std::initializer_list<T> _list);

		// 원소 접근
		[[nodiscard]] T& First();                  // DS_ASSERT(!IsEmpty())
		[[nodiscard]] const T& First() const;
		[[nodiscard]] T& Last();
		[[nodiscard]] const T& Last() const;

		// 반복자
		[[nodiscard]] Iterator      begin() noexcept;          // Iterator(sentinel.next)
		[[nodiscard]] ConstIterator begin() const noexcept;
		[[nodiscard]] Iterator      end() noexcept;            // Iterator(&sentinel)
		[[nodiscard]] ConstIterator end() const noexcept;

		[[nodiscard]] ReverseIterator      rbegin() noexcept;
		[[nodiscard]] ConstReverseIterator rbegin() const noexcept;
		[[nodiscard]] ReverseIterator      rend() noexcept;
		[[nodiscard]] ConstReverseIterator rend() const noexcept;

		// 크기
		[[nodiscard]] SizeType Size() const noexcept { return size; }
		[[nodiscard]] bool     IsEmpty() const noexcept { return size == 0; }
		void Clear() noexcept;

		// 추가 (뒤: Add, 앞: AddFirst)
		T& Add(const T& _value);
		T& Add(T&& _value);
		template<typename... Args>
		T& Emplace(Args&&... _args);

		T& AddFirst(const T& _value);
		T& AddFirst(T&& _value);
		template<typename... Args>
		T& EmplaceFirst(Args&&... _args);

		Iterator Insert(ConstIterator _pos, const T& _value);    // _pos 앞에 삽입, 새 원소 반환
		Iterator Insert(ConstIterator _pos, T&& _value);
		template<typename... Args>
		Iterator EmplaceAt(ConstIterator _pos, Args&&... _args);  // 실제 작업은 전부 여기서

		// 제거
		void Pop();                                  // 마지막 원소
		void PopFirst();                             // 첫 원소
		Iterator RemoveAt(ConstIterator _pos);       // 다음 원소의 반복자 반환
		SizeType Remove(const T& _value);            // 같은 값을 전부 제거, 제거한 개수 반환

		// 검색
		[[nodiscard]] Iterator      Find(const T& _value);       // 없으면 end()
		[[nodiscard]] ConstIterator Find(const T& _value) const;
		[[nodiscard]] bool          Contains(const T& _value) const;

		// 리스트 전용 연산
		void Splice(ConstIterator _pos, List& _other);   // _other의 노드를 통째로 옮김 (O(1), 할당 없음)
		void Reverse() noexcept;
		template<typename Compare = std::less<>>
		void Sort(Compare _compare = {});                // 병합 정렬 (std::sort는 양방향 반복자에서 동작 안 함)

		// 기타
		void Swap(List& _other) noexcept;
		[[nodiscard]] const AllocatorType& GetAllocator() const noexcept { return allocator; }
		[[nodiscard]] bool operator==(const List& _other) const;

	private:
		using NodeType = ListNode<T>;

		// 내부 헬퍼
		template<typename... Args>
		[[nodiscard]] NodeType* CreateNode(Args&&... _args);     // 할당 + 생성
		void DestroyNode(NodeType* _node) noexcept;              // 소멸 + 해제

		static void LinkBefore(ListNodeBase* _pos, ListNodeBase* _node) noexcept;   // _pos 앞에 끼우기
		static void Unlink(ListNodeBase* _node) noexcept;                           // 앞뒤를 서로 연결
		void StealNodes(List& _other) noexcept;                                       // _other의 노드를 전부 가져오기

		// 병합 정렬
		template<typename Compare>
		static ListNodeBase* SortRange(ListNodeBase*& _first, SizeType _count, Compare& _compare);
		template<typename Compare>
		static ListNodeBase* MergeRanges(ListNodeBase* _first, ListNodeBase* _mid, ListNodeBase* _last, Compare& _compare);

	private:
		ListNodeBase sentinel;      // prev = 마지막 노드, next = 첫 노드
		SizeType     size = 0;
		DS_NO_UNIQUE_ADDRESS AllocatorType allocator;
	};
}

#include "List.inl"