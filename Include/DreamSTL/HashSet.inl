#pragma once

#include "HashSet.h"

namespace DreamSTL
{
	// ---------------------------------------------------------------- 생성

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline HashSet<Key, Hash, KeyEqual, Allocator>::HashSet(std::initializer_list<Key> _list)
	{
		Reserve(static_cast<SizeType>(_list.size()));
		for (const Key& key : _list)
		{
			Add(key);
		}
	}

	// ---------------------------------------------------------------- 추가

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashSet<Key, Hash, KeyEqual, Allocator>::AddResult HashSet<Key, Hash, KeyEqual, Allocator>::Add(const Key& _key)
	{
		const auto [index, isAdded] = table.Emplace(_key, _key);
		return { Iterator(table.Data() + index), isAdded };
	}

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashSet<Key, Hash, KeyEqual, Allocator>::AddResult HashSet<Key, Hash, KeyEqual, Allocator>::Add(Key&& _key)
	{
		// 앞의 _key는 찾는 데만 쓰고, 정말 넣을 때만 뒤의 _key가 이동된다
		const auto [index, isAdded] = table.Emplace(_key, DreamSTL::Move(_key));
		return { Iterator(table.Data() + index), isAdded };
	}

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	template<typename... Args>
	inline typename HashSet<Key, Hash, KeyEqual, Allocator>::AddResult HashSet<Key, Hash, KeyEqual, Allocator>::Emplace(Args&&... _args)
	{
		return Add(Key(DreamSTL::Forward<Args>(_args)...));
	}

	// ---------------------------------------------------------------- 제거

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashSet<Key, Hash, KeyEqual, Allocator>::Iterator HashSet<Key, Hash, KeyEqual, Allocator>::RemoveAt(ConstIterator _pos)
	{
		// 빈 자리를 마지막 원소가 채우므로 같은 번호가 곧 "다음에 볼 원소"다
		const SizeType index = static_cast<SizeType>(_pos.Get() - table.Data());
		table.RemoveAt(index);
		return Iterator(table.Data() + index);
	}

	// ---------------------------------------------------------------- 검색

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashSet<Key, Hash, KeyEqual, Allocator>::Iterator HashSet<Key, Hash, KeyEqual, Allocator>::Find(const Key& _key) const
	{
		const SizeType index = table.Find(_key);
		return index == TableType::InvalidIndex ? end() : Iterator(table.Data() + index);
	}

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline bool HashSet<Key, Hash, KeyEqual, Allocator>::Contains(const Key& _key) const
	{
		return table.Find(_key) != TableType::InvalidIndex;
	}

	// ---------------------------------------------------------------- 기타

	template<typename Key, typename Hash, typename KeyEqual, typename Allocator>
	inline bool HashSet<Key, Hash, KeyEqual, Allocator>::operator==(const HashSet& _other) const
	{
		if (Size() != _other.Size()) return false;

		for (const Key& key : *this)
		{
			if (!_other.Contains(key)) return false;
		}
		return true;
	}
}
