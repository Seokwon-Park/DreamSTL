#pragma once

#include "HashMap.h"

namespace DreamSTL
{
	// ---------------------------------------------------------------- HashMapEntry

	template<typename Key, typename Value>
	inline HashMapEntry<Key, Value>::HashMapEntry(const Key& _key, const Value& _value)
		: key(_key), value(_value)
	{
	}

	template<typename Key, typename Value>
	template<typename KeyArg, typename... Args>
	inline HashMapEntry<Key, Value>::HashMapEntry(HashEntryInPlace, KeyArg&& _key, Args&&... _args)
		: key(DreamSTL::Forward<KeyArg>(_key)), value(DreamSTL::Forward<Args>(_args)...)
	{
	}

	template<std::size_t Index, typename Key, typename Value>
	inline decltype(auto) get(HashMapEntry<Key, Value>& _entry) noexcept
	{
		static_assert(Index < 2);
		if constexpr (Index == 0) return _entry.GetKey();
		else return _entry.GetValue();
	}

	template<std::size_t Index, typename Key, typename Value>
	inline decltype(auto) get(const HashMapEntry<Key, Value>& _entry) noexcept
	{
		static_assert(Index < 2);
		if constexpr (Index == 0) return _entry.GetKey();
		else return _entry.GetValue();
	}

	// for (auto [key, value] : map)처럼 복사해서 받을 때 쓰인다
	template<std::size_t Index, typename Key, typename Value>
	inline decltype(auto) get(HashMapEntry<Key, Value>&& _entry) noexcept
	{
		static_assert(Index < 2);
		if constexpr (Index == 0) return static_cast<const Key&&>(_entry.GetKey());
		else return static_cast<Value&&>(_entry.GetValue());
	}

	// ---------------------------------------------------------------- 생성

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline HashMap<Key, Value, Hash, KeyEqual, Allocator>::HashMap(std::initializer_list<ElementType> _list)
	{
		Reserve(static_cast<SizeType>(_list.size()));
		for (const ElementType& entry : _list)
		{
			Add(entry.GetKey(), entry.GetValue());
		}
	}

	// ---------------------------------------------------------------- 원소 접근

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline Value& HashMap<Key, Value, Hash, KeyEqual, Allocator>::operator[](const Key& _key)
	{
		return EmplaceInternal(_key).iterator->GetValue();
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline Value& HashMap<Key, Value, Hash, KeyEqual, Allocator>::operator[](Key&& _key)
	{
		return EmplaceInternal(DreamSTL::Move(_key)).iterator->GetValue();
	}

	// ---------------------------------------------------------------- 추가

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::Add(const Key& _key, const Value& _value)
	{
		return EmplaceInternal(_key, _value);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::Add(const Key& _key, Value&& _value)
	{
		return EmplaceInternal(_key, DreamSTL::Move(_value));
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::Add(Key&& _key, const Value& _value)
	{
		return EmplaceInternal(DreamSTL::Move(_key), _value);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::Add(Key&& _key, Value&& _value)
	{
		return EmplaceInternal(DreamSTL::Move(_key), DreamSTL::Move(_value));
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddOrAssign(const Key& _key, const Value& _value)
	{
		return AssignInternal(_key, _value);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddOrAssign(const Key& _key, Value&& _value)
	{
		return AssignInternal(_key, DreamSTL::Move(_value));
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddOrAssign(Key&& _key, const Value& _value)
	{
		return AssignInternal(DreamSTL::Move(_key), _value);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddOrAssign(Key&& _key, Value&& _value)
	{
		return AssignInternal(DreamSTL::Move(_key), DreamSTL::Move(_value));
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	template<typename... Args>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::Emplace(const Key& _key, Args&&... _args)
	{
		return EmplaceInternal(_key, DreamSTL::Forward<Args>(_args)...);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	template<typename... Args>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::Emplace(Key&& _key, Args&&... _args)
	{
		return EmplaceInternal(DreamSTL::Move(_key), DreamSTL::Forward<Args>(_args)...);
	}

	// ---------------------------------------------------------------- 제거

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::Iterator HashMap<Key, Value, Hash, KeyEqual, Allocator>::RemoveAt(ConstIterator _pos)
	{
		// 빈 자리를 마지막 원소가 채우므로 같은 번호가 곧 "다음에 볼 원소"다
		const SizeType index = static_cast<SizeType>(_pos.Get() - table.Data());
		table.RemoveAt(index);
		return Iterator(table.Data() + index);
	}

	// ---------------------------------------------------------------- 검색

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::Iterator HashMap<Key, Value, Hash, KeyEqual, Allocator>::Find(const Key& _key)
	{
		const SizeType index = table.Find(_key);
		return index == TableType::InvalidIndex ? end() : Iterator(table.Data() + index);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::ConstIterator HashMap<Key, Value, Hash, KeyEqual, Allocator>::Find(const Key& _key) const
	{
		const SizeType index = table.Find(_key);
		return index == TableType::InvalidIndex ? end() : ConstIterator(table.Data() + index);
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline bool HashMap<Key, Value, Hash, KeyEqual, Allocator>::Contains(const Key& _key) const
	{
		return table.Find(_key) != TableType::InvalidIndex;
	}

	// ---------------------------------------------------------------- 기타

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	inline bool HashMap<Key, Value, Hash, KeyEqual, Allocator>::operator==(const HashMap& _other) const
	{
		if (Size() != _other.Size()) return false;

		for (const ElementType& entry : *this)
		{
			const ConstIterator found = _other.Find(entry.GetKey());
			if (found == _other.end() || !(entry.GetValue() == found->GetValue())) return false;
		}
		return true;
	}

	// ---------------------------------------------------------------- 내부 헬퍼

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	template<typename KeyArg, typename... Args>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::EmplaceInternal(KeyArg&& _key, Args&&... _args)
	{
		// 앞의 _key는 찾는 데만 쓰고, 정말 넣을 때만 뒤의 _key가 이동된다
		const auto [index, isAdded] = table.Emplace(_key, HashEntryInPlace(), DreamSTL::Forward<KeyArg>(_key), DreamSTL::Forward<Args>(_args)...);
		return { Iterator(table.Data() + index), isAdded };
	}

	template<typename Key, typename Value, typename Hash, typename KeyEqual, typename Allocator>
	template<typename KeyArg, typename ValueArg>
	inline typename HashMap<Key, Value, Hash, KeyEqual, Allocator>::AddResult HashMap<Key, Value, Hash, KeyEqual, Allocator>::AssignInternal(KeyArg&& _key, ValueArg&& _value)
	{
		const AddResult result = EmplaceInternal(DreamSTL::Forward<KeyArg>(_key), DreamSTL::Forward<ValueArg>(_value));
		if (!result.isAdded)
		{
			// 이미 있던 키라면 위에서 _value를 건드리지 않았으므로 아직 쓸 수 있다
			result.iterator->GetValue() = DreamSTL::Forward<ValueArg>(_value);
		}
		return result;
	}
}
