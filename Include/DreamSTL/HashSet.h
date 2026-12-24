#pragma once
#include <functional>
#include <initializer_list>

#include "ContiguousIterator.h"
#include "Core.h"
#include "DefaultAllocator.h"
#include "HashTable.h"
#include "Utility.h"

namespace DreamSTL
{
	// 키만 담는 집합. 참조와 반복자가 무효가 되는 규칙은 HashMap과 같다
	template<typename Key, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>, typename Allocator = DefaultAllocator>
	class HashSet
	{
	public:
		// 타입
		using KeyType = Key;
		using ElementType = Key;
		using AllocatorType = Allocator;
		using SizeType = typename Allocator::SizeType;

		// 키를 바꾸면 표에서 찾을 수 없게 되므로 둘 다 const
		using Iterator = ContiguousIterator<const Key>;
		using ConstIterator = Iterator;
		using AddResult = HashAddResult<Iterator>;

	public:
		// 생성 (복사, 이동, 소멸은 자동 생성. 이동하면 _other는 빈 상태로)
		HashSet() = default;
		explicit HashSet(const AllocatorType& _allocator) : table(_allocator) {}
		HashSet(const Hash& _hash, const KeyEqual& _keyEqual, const AllocatorType& _allocator = AllocatorType())
			: table(_hash, _keyEqual, _allocator) {}
		HashSet(std::initializer_list<Key> _list);

		// 반복자 (범위 기반 for 지원)
		[[nodiscard]] Iterator begin() const noexcept { return Iterator(table.Data()); }
		[[nodiscard]] Iterator end() const noexcept { return Iterator(table.Data() + table.Size()); }

		// 크기 / 용량
		[[nodiscard]] SizeType Size() const noexcept { return table.Size(); }
		[[nodiscard]] SizeType Capacity() const noexcept { return table.Capacity(); }   // 원소가 움직이지 않고 담을 수 있는 개수
		[[nodiscard]] bool     IsEmpty() const noexcept { return table.IsEmpty(); }

		void Reserve(SizeType _count) { table.Reserve(_count); }
		void Clear() noexcept { table.Clear(); }                   // 용량은 유지

		// 추가. 이미 있으면 isAdded = false
		AddResult Add(const Key& _key);
		AddResult Add(Key&& _key);
		template<typename... Args>
		AddResult Emplace(Args&&... _args);                        // 비교하려면 키가 있어야 해서 먼저 만든 뒤 옮긴다

		// 제거
		bool Remove(const Key& _key) { return table.Remove(_key); }   // 지웠으면 true
		Iterator RemoveAt(ConstIterator _pos);                        // 다음에 볼 원소 반환. 순회하며 지울 수 있다

		// 검색
		[[nodiscard]] Iterator Find(const Key& _key) const;           // 없으면 end()
		[[nodiscard]] bool     Contains(const Key& _key) const;

		// 기타
		void Swap(HashSet& _other) noexcept { table.Swap(_other.table); }
		[[nodiscard]] const AllocatorType& GetAllocator() const noexcept { return table.GetAllocator(); }
		[[nodiscard]] bool operator==(const HashSet& _other) const;   // 순서는 상관없다

	private:
		struct EntryKey
		{
			static const Key& Get(const Key& _key) noexcept { return _key; }
		};
		using TableType = HashTable<Key, Key, EntryKey, Hash, KeyEqual, Allocator>;

	private:
		TableType table;
	};
}

#include "HashSet.inl"
