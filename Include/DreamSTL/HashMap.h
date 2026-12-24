#pragma once
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <type_traits>
#include <utility>

#include "ContiguousIterator.h"
#include "Core.h"
#include "DefaultAllocator.h"
#include "HashTable.h"
#include "Utility.h"

namespace DreamSTL
{
	// 원소를 제자리에서 만들라는 표시. HashMap이 내부에서만 쓴다
	struct HashEntryInPlace {};

	// 맵의 원소 하나. for (auto& [key, value] : map)으로 받을 수 있다
	//
	// 키를 const 멤버로 두면 재할당 때 이동할 수 없어 이동 전용 키를 담지 못한다.
	// 그래서 키는 평범한 멤버로 두고, 밖에는 const 참조만 내준다. 통째로 덮어쓰는 대입도 막는다
#if defined(_MSC_VER)
	#pragma warning(push)
	#pragma warning(disable: 4324)   // 과정렬 값을 담으면 키 뒤에 빈틈이 생기는 것은 당연하다
#endif
	template<typename Key, typename Value>
	class HashMapEntry
	{
	public:
		HashMapEntry(const Key& _key, const Value& _value);        // HashMap<int, int> m = { { 1, 2 }, { 3, 4 } };

		template<typename KeyArg, typename... Args>
		HashMapEntry(HashEntryInPlace, KeyArg&& _key, Args&&... _args);

		HashMapEntry(const HashMapEntry&) = default;
		HashMapEntry(HashMapEntry&&) = default;
		HashMapEntry& operator=(const HashMapEntry&) = delete;
		HashMapEntry& operator=(HashMapEntry&&) = delete;

		[[nodiscard]] const Key& GetKey() const noexcept { return key; }
		[[nodiscard]] Value& GetValue() noexcept { return value; }
		[[nodiscard]] const Value& GetValue() const noexcept { return value; }

	private:
		Key key;
		Value value;
	};
#if defined(_MSC_VER)
	#pragma warning(pop)
#endif

	// 구조적 바인딩([key, value])이 부르는 함수. 이름이 소문자 get이어야 컴파일러가 찾는다
	template<std::size_t Index, typename Key, typename Value>
	[[nodiscard]] decltype(auto) get(HashMapEntry<Key, Value>& _entry) noexcept;
	template<std::size_t Index, typename Key, typename Value>
	[[nodiscard]] decltype(auto) get(const HashMapEntry<Key, Value>& _entry) noexcept;
	template<std::size_t Index, typename Key, typename Value>
	[[nodiscard]] decltype(auto) get(HashMapEntry<Key, Value>&& _entry) noexcept;

	// 키 -> 값. 내부 구조는 HashTable.h 참고
	//
	// 주의: std::unordered_map과 달리 원소의 주소가 유지되지 않는다
	//   - 추가: Size()가 Capacity()를 넘는 순간 모든 참조와 반복자가 무효. 미리 Reserve하면 그 안에서는 유지된다
	//   - 제거: 지운 원소와 마지막 원소의 참조, 그리고 end()가 무효
	//   - 이미 있는 키의 Add, AddOrAssign, operator[]는 아무것도 옮기지 않는다
	template<typename Key, typename Value, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>, typename Allocator = DefaultAllocator>
	class HashMap
	{
	public:
		// 타입
		using KeyType = Key;
		using ValueType = Value;
		using ElementType = HashMapEntry<Key, Value>;
		using AllocatorType = Allocator;
		using SizeType = typename Allocator::SizeType;

		using Iterator = ContiguousIterator<ElementType>;
		using ConstIterator = ContiguousIterator<const ElementType>;
		using AddResult = HashAddResult<Iterator>;

	public:
		// 생성 (복사, 이동, 소멸은 자동 생성. 이동하면 _other는 빈 상태로)
		HashMap() = default;
		explicit HashMap(const AllocatorType& _allocator) : table(_allocator) {}
		HashMap(const Hash& _hash, const KeyEqual& _keyEqual, const AllocatorType& _allocator = AllocatorType())
			: table(_hash, _keyEqual, _allocator) {}
		HashMap(std::initializer_list<ElementType> _list);         // 같은 키가 여러 번 나오면 처음 것만

		// 원소 접근
		Value& operator[](const Key& _key);                        // 없으면 Value()를 만들어 넣는다
		Value& operator[](Key&& _key);

		// 반복자 (범위 기반 for 지원)
		[[nodiscard]] Iterator      begin() noexcept { return Iterator(table.Data()); }
		[[nodiscard]] ConstIterator begin() const noexcept { return ConstIterator(table.Data()); }
		[[nodiscard]] Iterator      end() noexcept { return Iterator(table.Data() + table.Size()); }
		[[nodiscard]] ConstIterator end() const noexcept { return ConstIterator(table.Data() + table.Size()); }

		// 크기 / 용량
		[[nodiscard]] SizeType Size() const noexcept { return table.Size(); }
		[[nodiscard]] SizeType Capacity() const noexcept { return table.Capacity(); }   // 원소가 움직이지 않고 담을 수 있는 개수
		[[nodiscard]] bool     IsEmpty() const noexcept { return table.IsEmpty(); }

		void Reserve(SizeType _count) { table.Reserve(_count); }
		void Clear() noexcept { table.Clear(); }                   // 용량은 유지

		// 추가. 키가 이미 있으면 값을 건드리지 않고 isAdded = false (인자도 이동되지 않는다)
		AddResult Add(const Key& _key, const Value& _value);
		AddResult Add(const Key& _key, Value&& _value);
		AddResult Add(Key&& _key, const Value& _value);
		AddResult Add(Key&& _key, Value&& _value);

		// 추가하거나, 이미 있으면 값을 덮어쓴다
		AddResult AddOrAssign(const Key& _key, const Value& _value);
		AddResult AddOrAssign(const Key& _key, Value&& _value);
		AddResult AddOrAssign(Key&& _key, const Value& _value);
		AddResult AddOrAssign(Key&& _key, Value&& _value);

		// 키가 없을 때만 Value(_args...)를 제자리에 만든다
		template<typename... Args>
		AddResult Emplace(const Key& _key, Args&&... _args);
		template<typename... Args>
		AddResult Emplace(Key&& _key, Args&&... _args);

		// 제거
		bool Remove(const Key& _key) { return table.Remove(_key); }   // 지웠으면 true
		Iterator RemoveAt(ConstIterator _pos);                        // 다음에 볼 원소 반환. 순회하며 지울 수 있다

		// 검색
		[[nodiscard]] Iterator      Find(const Key& _key);            // 없으면 end()
		[[nodiscard]] ConstIterator Find(const Key& _key) const;
		[[nodiscard]] bool          Contains(const Key& _key) const;

		// 기타
		void Swap(HashMap& _other) noexcept { table.Swap(_other.table); }
		[[nodiscard]] const AllocatorType& GetAllocator() const noexcept { return table.GetAllocator(); }
		[[nodiscard]] bool operator==(const HashMap& _other) const;   // 순서는 상관없다

	private:
		struct EntryKey
		{
			static const Key& Get(const ElementType& _entry) noexcept { return _entry.GetKey(); }
		};
		using TableType = HashTable<Key, ElementType, EntryKey, Hash, KeyEqual, Allocator>;

		// 내부 헬퍼. const Key&와 Key&& 경로를 하나로 모은다
		template<typename KeyArg, typename... Args>
		AddResult EmplaceInternal(KeyArg&& _key, Args&&... _args);
		template<typename KeyArg, typename ValueArg>
		AddResult AssignInternal(KeyArg&& _key, ValueArg&& _value);

	private:
		TableType table;
	};
}

// 구조적 바인딩 지원. 이 특수화는 std 안에 있어야 한다
template<typename Key, typename Value>
struct std::tuple_size<DreamSTL::HashMapEntry<Key, Value>> : std::integral_constant<std::size_t, 2> {};

template<typename Key, typename Value>
struct std::tuple_element<0, DreamSTL::HashMapEntry<Key, Value>> { using type = const Key; };

template<typename Key, typename Value>
struct std::tuple_element<1, DreamSTL::HashMapEntry<Key, Value>> { using type = Value; };

#include "HashMap.inl"
