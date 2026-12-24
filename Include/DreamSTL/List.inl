#pragma once

#include <utility>

#include "List.h"

namespace DreamSTL
{
	// ---------------------------------------------------------------- 생성 / 소멸

	template<typename T, typename Allocator>
	inline List<T, Allocator>::List(SizeType _count, const T& _value)
	{
		for (SizeType i = 0; i < _count; ++i)
		{
			Add(_value);
		}
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::List(std::initializer_list<T> _list)
	{
		for (const T& elem : _list)
		{
			Add(elem);
		}
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::List(const List& _other)
		: allocator(_other.allocator)
	{
		for (const T& elem : _other)
		{
			Add(elem);
		}
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::List(List&& _other) noexcept
		: allocator(DreamSTL::Move(_other.allocator))
	{
		StealNodes(_other);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::~List()
	{
		Clear();
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>& List<T, Allocator>::operator=(const List& _other)
	{
		if (this != &_other)
		{
			List temp(_other);
			Swap(temp);
		}
		return *this;
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>& List<T, Allocator>::operator=(List&& _other) noexcept
	{
		if (this != &_other)
		{
			Clear();   // 기존 노드는 기존 할당자로 해제해야 하므로 할당자를 바꾸기 전에 비운다
			allocator = DreamSTL::Move(_other.allocator);
			StealNodes(_other);
		}
		return *this;
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>& List<T, Allocator>::operator=(std::initializer_list<T> _list)
	{
		Clear();
		for (const T& elem : _list)
		{
			Add(elem);
		}
		return *this;
	}

	// ---------------------------------------------------------------- 원소 접근

	template<typename T, typename Allocator>
	inline T& List<T, Allocator>::First()
	{
		DS_ASSERT(!IsEmpty());
		return *begin();
	}

	template<typename T, typename Allocator>
	inline const T& List<T, Allocator>::First() const
	{
		DS_ASSERT(!IsEmpty());
		return *begin();
	}

	template<typename T, typename Allocator>
	inline T& List<T, Allocator>::Last()
	{
		DS_ASSERT(!IsEmpty());
		return *--end();
	}

	template<typename T, typename Allocator>
	inline const T& List<T, Allocator>::Last() const
	{
		DS_ASSERT(!IsEmpty());
		return *--end();
	}

	// ---------------------------------------------------------------- 반복자

	template<typename T, typename Allocator>
	inline List<T, Allocator>::Iterator List<T, Allocator>::begin() noexcept
	{
		return Iterator(sentinel.next);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ConstIterator List<T, Allocator>::begin() const noexcept
	{
		return ConstIterator(sentinel.next);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::Iterator List<T, Allocator>::end() noexcept
	{
		return Iterator(&sentinel);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ConstIterator List<T, Allocator>::end() const noexcept
	{
		// ListIterator는 노드를 ListNodeBase*로 들고 있다. ConstIterator로는 값을 바꿀 수 없으므로 안전하다
		return ConstIterator(const_cast<ListNodeBase*>(&sentinel));
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ReverseIterator List<T, Allocator>::rbegin() noexcept
	{
		return ReverseIterator(end());
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ConstReverseIterator List<T, Allocator>::rbegin() const noexcept
	{
		return ConstReverseIterator(end());
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ReverseIterator List<T, Allocator>::rend() noexcept
	{
		return ReverseIterator(begin());
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ConstReverseIterator List<T, Allocator>::rend() const noexcept
	{
		return ConstReverseIterator(begin());
	}

	// ---------------------------------------------------------------- 추가

	template<typename T, typename Allocator>
	inline T& List<T, Allocator>::Add(const T& _value)
	{
		return *EmplaceAt(end(), _value);
	}

	template<typename T, typename Allocator>
	inline T& List<T, Allocator>::Add(T&& _value)
	{
		return *EmplaceAt(end(), DreamSTL::Move(_value));
	}

	template<typename T, typename Allocator>
	template<typename... Args>
	inline T& List<T, Allocator>::Emplace(Args&&... _args)
	{
		return *EmplaceAt(end(), DreamSTL::Forward<Args>(_args)...);
	}

	template<typename T, typename Allocator>
	inline T& List<T, Allocator>::AddFirst(const T& _value)
	{
		return *EmplaceAt(begin(), _value);
	}

	template<typename T, typename Allocator>
	inline T& List<T, Allocator>::AddFirst(T&& _value)
	{
		return *EmplaceAt(begin(), DreamSTL::Move(_value));
	}

	template<typename T, typename Allocator>
	template<typename... Args>
	inline T& List<T, Allocator>::EmplaceFirst(Args&&... _args)
	{
		return *EmplaceAt(begin(), DreamSTL::Forward<Args>(_args)...);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::Iterator List<T, Allocator>::Insert(ConstIterator _pos, const T& _value)
	{
		return EmplaceAt(_pos, _value);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::Iterator List<T, Allocator>::Insert(ConstIterator _pos, T&& _value)
	{
		return EmplaceAt(_pos, DreamSTL::Move(_value));
	}

	// 모든 추가 함수가 거치는 곳. _pos가 end()면 센티넬 앞, 즉 맨 뒤에 들어간다
	template<typename T, typename Allocator>
	template<typename... Args>
	inline List<T, Allocator>::Iterator List<T, Allocator>::EmplaceAt(ConstIterator _pos, Args&&... _args)
	{
		NodeType* node = CreateNode(DreamSTL::Forward<Args>(_args)...);
		LinkBefore(_pos.GetNode(), node);
		++size;
		return Iterator(node);
	}

	// ---------------------------------------------------------------- 제거

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::Pop()
	{
		DS_ASSERT(!IsEmpty());
		RemoveAt(--end());
	}

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::PopFirst()
	{
		DS_ASSERT(!IsEmpty());
		RemoveAt(begin());
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::Iterator List<T, Allocator>::RemoveAt(ConstIterator _pos)
	{
		ListNodeBase* node = _pos.GetNode();
		DS_ASSERT(node != &sentinel);   // end()는 지울 수 없다

		ListNodeBase* next = node->next;
		Unlink(node);
		DestroyNode(static_cast<NodeType*>(node));
		--size;
		return Iterator(next);
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::SizeType List<T, Allocator>::Remove(const T& _value)
	{
		// _value가 이 리스트의 원소일 수 있다. 바로 해제하면 남은 비교에서 사라진 값을 읽게 되므로,
		// 지울 노드를 removed로 옮겨 두고 비교가 모두 끝난 뒤 함수가 끝날 때 한꺼번에 해제한다.
		List removed(allocator);

		ListNodeBase* cur = sentinel.next;
		while (cur != &sentinel)
		{
			ListNodeBase* next = cur->next;
			if (static_cast<NodeType*>(cur)->value == _value)
			{
				Unlink(cur);
				LinkBefore(&removed.sentinel, cur);
				--size;
				++removed.size;
			}
			cur = next;
		}
		return removed.size;
	}

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::Clear() noexcept
	{
		ListNodeBase* cur = sentinel.next;
		while (cur != &sentinel)
		{
			ListNodeBase* next = cur->next;   // cur을 해제하기 전에 다음 주소를 저장
			DestroyNode(static_cast<NodeType*>(cur));
			cur = next;
		}
		sentinel.next = &sentinel;
		sentinel.prev = &sentinel;
		size = 0;
	}

	// ---------------------------------------------------------------- 검색 / 비교

	template<typename T, typename Allocator>
	inline List<T, Allocator>::Iterator List<T, Allocator>::Find(const T& _value)
	{
		Iterator it = begin();
		while (it != end() && !(*it == _value))
		{
			++it;
		}
		return it;
	}

	template<typename T, typename Allocator>
	inline List<T, Allocator>::ConstIterator List<T, Allocator>::Find(const T& _value) const
	{
		ConstIterator it = begin();
		while (it != end() && !(*it == _value))
		{
			++it;
		}
		return it;
	}

	template<typename T, typename Allocator>
	inline bool List<T, Allocator>::Contains(const T& _value) const
	{
		return Find(_value) != end();
	}

	template<typename T, typename Allocator>
	inline bool List<T, Allocator>::operator==(const List& _other) const
	{
		if (size != _other.size)
			return false;

		ConstIterator other = _other.begin();
		for (const T& elem : *this)
		{
			if (!(elem == *other))
				return false;
			++other;
		}
		return true;
	}

	// ---------------------------------------------------------------- 리스트 전용 연산

	// 할당자가 상태를 가진다면 두 리스트의 할당자가 서로의 메모리를 해제할 수 있어야 한다
	template<typename T, typename Allocator>
	inline void List<T, Allocator>::Splice(ConstIterator _pos, List& _other)
	{
		DS_ASSERT(this != &_other);
		if (_other.IsEmpty())
			return;

		ListNodeBase* pos = _pos.GetNode();
		ListNodeBase* before = pos->prev;
		ListNodeBase* first = _other.sentinel.next;
		ListNodeBase* last = _other.sentinel.prev;

		// before <-> [first ... last] <-> pos
		before->next = first;
		first->prev = before;
		last->next = pos;
		pos->prev = last;
		size += _other.size;

		_other.sentinel.next = &_other.sentinel;
		_other.sentinel.prev = &_other.sentinel;
		_other.size = 0;
	}

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::Reverse() noexcept
	{
		// 센티넬까지 포함해 모든 노드의 앞뒤를 바꾼다
		ListNodeBase* cur = &sentinel;
		do
		{
			DreamSTL::Swap(cur->prev, cur->next);
			cur = cur->prev;   // 방금 바꿨으므로 원래의 next는 prev에 있다
		} while (cur != &sentinel);
	}

	// 같은 값끼리의 원래 순서가 유지된다(안정 정렬). 값은 옮기지 않고 링크만 바꾼다
	template<typename T, typename Allocator>
	template<typename Compare>
	inline void List<T, Allocator>::Sort(Compare _compare)
	{
		ListNodeBase* first = sentinel.next;
		SortRange(first, size, _compare);
	}

	// ---------------------------------------------------------------- 기타

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::Swap(List& _other) noexcept
	{
		if (this == &_other)
			return;

		List temp(DreamSTL::Move(_other));
		_other.StealNodes(*this);
		StealNodes(temp);

		_other.allocator = DreamSTL::Move(allocator);
		allocator = DreamSTL::Move(temp.allocator);
	}

	// ---------------------------------------------------------------- 내부 헬퍼

	template<typename T, typename Allocator>
	template<typename... Args>
	inline List<T, Allocator>::NodeType* List<T, Allocator>::CreateNode(Args&&... _args)
	{
		void* raw = allocator.Allocate(sizeof(NodeType), alignof(NodeType));
		return new (raw) NodeType(DreamSTL::Forward<Args>(_args)...);
	}

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::DestroyNode(NodeType* _node) noexcept
	{
		_node->~NodeType();
		allocator.Deallocate(_node, sizeof(NodeType), alignof(NodeType));
	}

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::LinkBefore(ListNodeBase* _pos, ListNodeBase* _node) noexcept
	{
		_node->prev = _pos->prev;
		_node->next = _pos;
		_pos->prev->next = _node;
		_pos->prev = _node;
	}

	template<typename T, typename Allocator>
	inline void List<T, Allocator>::Unlink(ListNodeBase* _node) noexcept
	{
		_node->prev->next = _node->next;
		_node->next->prev = _node->prev;
	}

	// _other의 노드를 모두 가져오고 _other는 빈 상태로 만든다. 부르기 전에 이 리스트는 비어 있어야 한다
	template<typename T, typename Allocator>
	inline void List<T, Allocator>::StealNodes(List& _other) noexcept
	{
		DS_ASSERT(IsEmpty());
		if (_other.IsEmpty())
			return;   // 빈 리스트의 링크는 _other의 센티넬 자신을 가리키므로 가져오면 안 된다

		sentinel.next = _other.sentinel.next;
		sentinel.prev = _other.sentinel.prev;
		size = _other.size;

		// 첫 노드와 마지막 노드는 아직 _other의 센티넬을 가리키고 있다. 내 센티넬로 고친다
		sentinel.next->prev = &sentinel;
		sentinel.prev->next = &sentinel;

		_other.sentinel.next = &_other.sentinel;
		_other.sentinel.prev = &_other.sentinel;
		_other.size = 0;
	}

	// _first부터 _count개를 정렬한다. _first는 정렬된 구간의 첫 노드로 바뀌고, 구간 바로 다음 노드를 반환한다.
	// 모든 순간에 링크가 온전하므로 비교 함수가 예외를 던져도 노드를 잃어버리지 않는다.
	template<typename T, typename Allocator>
	template<typename Compare>
	inline ListNodeBase* List<T, Allocator>::SortRange(ListNodeBase*& _first, SizeType _count, Compare& _compare)
	{
		if (_count == 0)
			return _first;
		if (_count == 1)
			return _first->next;

		const SizeType half = _count / 2;
		ListNodeBase* mid = SortRange(_first, half, _compare);
		ListNodeBase* last = SortRange(mid, _count - half, _compare);
		_first = MergeRanges(_first, mid, last, _compare);
		return last;
	}

	// 정렬된 [_first, _mid)와 [_mid, _last)를 합치고 첫 노드를 반환한다. 두 구간 모두 비어 있지 않아야 한다
	template<typename T, typename Allocator>
	template<typename Compare>
	inline ListNodeBase* List<T, Allocator>::MergeRanges(ListNodeBase* _first, ListNodeBase* _mid, ListNodeBase* _last, Compare& _compare)
	{
		auto isLess = [&_compare](ListNodeBase* _a, ListNodeBase* _b) -> bool
		{
			return _compare(static_cast<NodeType*>(_a)->value, static_cast<NodeType*>(_b)->value);
		};

		ListNodeBase* const before = _first->prev;
		for (;;)
		{
			// 1. 왼쪽에서 제자리에 있는 노드는 지나간다. 같으면 왼쪽이 먼저이므로 안정 정렬이 된다
			while (!isLess(_mid, _first))
			{
				_first = _first->next;
				if (_first == _mid)
					return before->next;   // 왼쪽이 끝났다. 남은 오른쪽은 이미 제자리
			}

			// 2. 오른쪽에서 _first보다 작은 노드가 어디까지 이어지는지 찾는다: [runFirst, _mid)
			ListNodeBase* const runFirst = _mid;
			do
			{
				_mid = _mid->next;
			} while (_mid != _last && isLess(_mid, _first));

			// 3. 그 묶음을 통째로 _first 앞으로 옮긴다. 묶음 안쪽의 링크는 그대로 둔다
			ListNodeBase* const runLast = _mid->prev;
			runFirst->prev->next = _mid;
			_mid->prev = runFirst->prev;

			runFirst->prev = _first->prev;
			_first->prev->next = runFirst;
			runLast->next = _first;
			_first->prev = runLast;

			if (_mid == _last)
				return before->next;       // 오른쪽이 끝났다. 남은 왼쪽은 이미 제자리
		}
	}
}
