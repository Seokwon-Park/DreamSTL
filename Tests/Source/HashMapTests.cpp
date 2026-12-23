// Tests/Source/HashMapTests.cpp
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <vector>

#include "DreamSTL/HashMap.h"
#include "DreamSTL/UniquePtr.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::HashMap;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	struct LifetimeHash
	{
		std::size_t operator()(const LifetimeCounter& _value) const { return std::hash<int>()(_value.value); }
	};

	// 모든 키가 한 자리에 몰리는 최악의 해시
	struct SameHash
	{
		template<typename T>
		std::size_t operator()(const T&) const { return 7; }
	};

	// 값을 그대로 돌려주는 해시 (libstdc++의 std::hash<int>와 같다)
	struct IdentityHash
	{
		std::size_t operator()(std::uint64_t _value) const { return static_cast<std::size_t>(_value); }
	};

	// 정수가 아니어서 해시를 저장하는 키. 해시를 계산한 횟수를 센다
	struct ClassKey
	{
		int value;
		ClassKey(int _value) : value(_value) {}
		operator int() const { return value; }
	};

	struct ClassKeyHash
	{
		static inline int calls = 0;
		std::size_t operator()(const ClassKey& _key) const { ++calls; return std::hash<int>()(_key.value); }
	};

	struct AllocationStats
	{
		int liveBlocks = 0;
		long long liveBytes = 0;
		int allocations = 0;
	};

	// 상태가 있는 할당자. 할당한 곳과 다른 할당자로 해제하면 통계가 0으로 돌아오지 않는다
	struct TrackingAllocator
	{
		using SizeType = unsigned int;

		AllocationStats* stats = nullptr;

		[[nodiscard]] void* Allocate(std::size_t _bytes, std::size_t _alignment)
		{
			++stats->allocations;
			++stats->liveBlocks;
			stats->liveBytes += static_cast<long long>(_bytes);
			return DreamSTL::DefaultAllocator().Allocate(_bytes, _alignment);
		}

		void Deallocate(void* _ptr, std::size_t _bytes, std::size_t _alignment) noexcept
		{
			--stats->liveBlocks;
			stats->liveBytes -= static_cast<long long>(_bytes);
			DreamSTL::DefaultAllocator().Deallocate(_ptr, _bytes, _alignment);
		}

		bool operator==(const TrackingAllocator&) const = default;
	};

	struct NoDefault
	{
		explicit NoDefault(int _a, int _b) : sum(_a + _b) {}
		int sum;
	};

	// 대입할 수 없는 타입. 지울 때 대입을 쓰면 컴파일되지 않는다
	struct NotAssignable
	{
		const int value;
	};

	struct alignas(64) OverAligned
	{
		int value = 0;
		int filler[15] = {};
	};

	bool IsAligned(const void* _ptr, std::size_t _alignment)
	{
		return reinterpret_cast<std::uintptr_t>(_ptr) % _alignment == 0;
	}

	std::uint32_t NextRandom(std::uint32_t& _state)
	{
		_state ^= _state << 13;
		_state ^= _state >> 17;
		_state ^= _state << 5;
		return _state;
	}

	template<typename Map>
	bool SameAsReference(Map& _map, const std::unordered_map<int, int>& _reference)
	{
		if (_map.Size() != _reference.size()) return false;

		std::size_t visited = 0;
		for (const auto& [key, value] : _map)
		{
			auto found = _reference.find(key);
			if (found == _reference.end() || found->second != value) return false;
			++visited;
		}
		for (const auto& [key, value] : _reference)
		{
			auto found = _map.Find(key);
			if (found == _map.end() || found->GetValue() != value) return false;
		}
		return visited == _reference.size();
	}

	template<typename Map>
	void RunRandomTest(int _operations, std::uint32_t _keyRange, std::uint32_t _seed)
	{
		Map map;
		std::unordered_map<int, int> reference;
		std::uint32_t state = _seed;

		for (int i = 0; i < _operations; ++i)
		{
			const int key = static_cast<int>(NextRandom(state) % _keyRange);
			switch (NextRandom(state) % 10)
			{
			case 0: case 1: case 2:
				REQUIRE(map.Add(key, i).isAdded == reference.try_emplace(key, i).second);
				break;
			case 3:
				REQUIRE(map.AddOrAssign(key, i).isAdded == reference.insert_or_assign(key, i).second);
				break;
			case 4:
				REQUIRE(++map[key] == ++reference[key]);
				break;
			case 5: case 6: case 7:
				REQUIRE(map.Remove(key) == (reference.erase(key) == 1));
				break;
			case 8:
				REQUIRE(map.Contains(key) == reference.contains(key));
				break;
			default:
				if (auto found = map.Find(key); found != map.end())
				{
					map.RemoveAt(found);
					REQUIRE(reference.erase(key) == 1);
				}
				break;
			}

			if (i % 20000 == 19999)
			{
				map.Clear();
				reference.clear();
			}
			if (i % 997 == 0) REQUIRE(SameAsReference(map, reference));
		}
		CHECK(SameAsReference(map, reference));
	}
}

// ---------------------------------------------------------------- 컴파일 시간 검사

static_assert(std::is_same_v<decltype(HashMap<int, int>().begin()->GetKey()), const int&>);
static_assert(!std::is_copy_assignable_v<DreamSTL::HashMapEntry<int, int>>);
static_assert(!std::is_move_assignable_v<DreamSTL::HashMapEntry<int, int>>);
static_assert(std::is_nothrow_move_constructible_v<HashMap<std::string, int>>);
static_assert(std::is_nothrow_move_assignable_v<HashMap<std::string, int>>);
static_assert(DreamSTL::IsContiguousIterator<HashMap<int, int>::Iterator>);
static_assert(std::forward_iterator<HashMap<int, int>::Iterator>);
static_assert(std::is_convertible_v<HashMap<int, int>::Iterator, HashMap<int, int>::ConstIterator>);
static_assert(!std::is_convertible_v<HashMap<int, int>::ConstIterator, HashMap<int, int>::Iterator>);

// ---------------------------------------------------------------- 기본

TEST(HashMap, DefaultIsEmpty)
{
	AllocationStats stats;
	HashMap<int, int, std::hash<int>, std::equal_to<int>, TrackingAllocator> map(TrackingAllocator{ &stats });
	CHECK(map.IsEmpty());
	CHECK(map.Size() == 0);
	CHECK(map.begin() == map.end());
	CHECK(map.Find(1) == map.end());
	CHECK(!map.Contains(1));
	CHECK(!map.Remove(1));
	map.Clear();
	CHECK(stats.allocations == 0);
}

TEST(HashMap, AddDoesNotOverwrite)
{
	HashMap<std::string, int> map;
	auto [first, isFirstAdded] = map.Add("a", 1);
	CHECK(isFirstAdded);
	CHECK(first->GetKey() == "a" && first->GetValue() == 1);

	auto [second, isSecondAdded] = map.Add("a", 2);
	CHECK(!isSecondAdded);
	CHECK(second->GetValue() == 1);
	CHECK(map.Size() == 1);
}

TEST(HashMap, AddOrAssignOverwrites)
{
	HashMap<std::string, int> map;
	CHECK(map.AddOrAssign("a", 1).isAdded);
	CHECK(!map.AddOrAssign("a", 2).isAdded);
	CHECK(map["a"] == 2);
	CHECK(map.Size() == 1);
}

TEST(HashMap, IndexCreatesZeroValue)
{
	HashMap<std::string, int> map;
	CHECK(map["a"] == 0);
	map["a"] = 5;
	++map["a"];
	CHECK(map["a"] == 6);
	CHECK(map.Size() == 1);
}

TEST(HashMap, InitializerListKeepsFirst)
{
	const HashMap<int, std::string> map = { { 1, "one" }, { 2, "two" }, { 1, "uno" } };
	CHECK(map.Size() == 2);
	REQUIRE(map.Contains(1));
	CHECK(map.Find(1)->GetValue() == "one");
	CHECK(map.Find(3) == map.end());
}

TEST(HashMap, StructuredBinding)
{
	HashMap<int, std::string> map = { { 1, "a" }, { 2, "b" }, { 3, "c" } };
	for (auto& [key, value] : map)
	{
		static_assert(std::is_const_v<std::remove_reference_t<decltype((key))>>);
		static_assert(!std::is_const_v<std::remove_reference_t<decltype((value))>>);
		value += std::to_string(key);
	}

	int sum = 0;
	const auto& constMap = map;
	for (const auto& [key, value] : constMap)
	{
		static_assert(std::is_const_v<std::remove_reference_t<decltype((value))>>);
		CHECK(value.back() == static_cast<char>('0' + key));
		sum += key;
	}
	CHECK(sum == 6);

	for (auto [key, value] : map) value = "copy";   // 복사본이므로 맵은 그대로
	for (const auto [key, value] : map) CHECK(value.size() == 2);
	CHECK(map[2] == "b2");
}

TEST(HashMap, IterationFollowsInsertionOrder)
{
	HashMap<int, int> map;
	for (int i = 0; i < 1000; ++i) map.Add(i * 37, i);

	int expected = 0;
	for (const auto& [key, value] : map) CHECK(value == expected++);
	CHECK(expected == 1000);
}

TEST(HashMap, OtherKeyTypes)
{
	enum class Stage { Vertex, Pixel };
	HashMap<Stage, int> byEnum;
	byEnum[Stage::Pixel] = 3;
	CHECK(byEnum.Contains(Stage::Pixel) && !byEnum.Contains(Stage::Vertex));

	int a = 0, b = 0;
	HashMap<int*, int> byPointer;
	byPointer[&a] = 1;
	CHECK(byPointer.Contains(&a) && !byPointer.Contains(&b));

	HashMap<std::type_index, int> byType;   // 기본 생성자가 없는 키
	byType[std::type_index(typeid(int))] = 1;
	CHECK(byType.Contains(std::type_index(typeid(int))) && !byType.Contains(std::type_index(typeid(float))));
}

// ---------------------------------------------------------------- 제거

TEST(HashMap, RemoveReportsResult)
{
	HashMap<int, int> map = { { 1, 10 }, { 2, 20 }, { 3, 30 } };
	CHECK(map.Remove(1));
	CHECK(!map.Remove(1));
	CHECK(map.Size() == 2);
	CHECK(map[2] == 20 && map[3] == 30);
	CHECK(map.Remove(3) && map.Remove(2));
	CHECK(map.IsEmpty());
}

TEST(HashMap, RemoveByOwnKey)
{
	HashMap<std::string, int> map;
	for (int i = 0; i < 20; ++i) map.Add("a key that does not fit in the small buffer " + std::to_string(i), i);
	while (!map.IsEmpty()) REQUIRE(map.Remove(map.begin()->GetKey()));
}

TEST(HashMap, RemoveAtVisitsEachOnce)
{
	HashMap<int, int> map;
	for (int i = 0; i < 1000; ++i) map.Add(i, 0);

	int visited = 0;
	for (auto it = map.begin(); it != map.end();)
	{
		++visited;
		REQUIRE(it->GetValue() == 0);
		it->GetValue() = 1;
		if (it->GetKey() % 3 == 0) it = map.RemoveAt(it);
		else ++it;
	}
	CHECK(visited == 1000);
	CHECK(map.Size() == 666);
	for (int i = 0; i < 1000; ++i) CHECK(map.Contains(i) == (i % 3 != 0));
}

TEST(HashMap, ClearKeepsCapacity)
{
	AllocationStats stats;
	HashMap<int, int, std::hash<int>, std::equal_to<int>, TrackingAllocator> map(TrackingAllocator{ &stats });
	for (int i = 0; i < 100; ++i) map.Add(i, i);
	const int allocations = stats.allocations;

	map.Clear();
	CHECK(map.IsEmpty() && !map.Contains(5));
	for (int i = 0; i < 100; ++i) map.Add(i, -i);
	CHECK(map[5] == -5);
	CHECK(stats.allocations == allocations);
}

TEST(HashMap, NoLeak)
{
	LifetimeScope scope;
	HashMap<LifetimeCounter, LifetimeCounter, LifetimeHash> map;
	for (int i = 0; i < 200; ++i) map.Add(i, i * 2);
	for (int i = 0; i < 200; i += 2) CHECK(map.Remove(i));
	for (int i = 1; i < 200; i += 2) CHECK(map[i] == i * 2);

	HashMap<LifetimeCounter, LifetimeCounter, LifetimeHash> copy = map;
	CHECK(copy == map);
	map.Clear();
	CHECK(copy.Size() == 100);
	map = copy;
	copy = std::move(map);
	CHECK(copy.Size() == 100 && copy[1] == 2);
}

// ---------------------------------------------------------------- 용량과 참조

TEST(HashMap, ReserveKeepsAddresses)
{
	AllocationStats stats;
	HashMap<int, int, std::hash<int>, std::equal_to<int>, TrackingAllocator> map(TrackingAllocator{ &stats });
	map.Reserve(1000);
	CHECK(map.Capacity() >= 1000);
	const int allocations = stats.allocations;

	int* first = &map[0];
	for (int i = 1; i < 1000; ++i) map.Add(i, i);
	CHECK(first == &map[0]);
	CHECK(stats.allocations == allocations);
}

TEST(HashMap, ExistingKeyMovesNothing)
{
	// 가득 찬 상태에서도 있는 키에 접근하는 것만으로 재할당되면 안 된다 (순회 중 map[key] = ... 허용)
	HashMap<int, int> map;
	for (int i = 0; map.Size() < 6; ++i) map.Add(i, i);
	while (map.Size() < map.Capacity()) map.Add(static_cast<int>(map.Size()), 0);

	const auto* data = &*map.begin();
	for (const auto& [key, value] : map)
	{
		map[key] = 9;
		map.Add(key, 1);
		map.AddOrAssign(key, 2);
	}
	CHECK(data == &*map.begin());
}

TEST(HashMap, SelfReferenceDuringGrowth)
{
	HashMap<std::string, std::string> map;
	map.Add("a key that does not fit in the small buffer", "a value that does not fit in the small buffer");

	// 매번 맵 안의 원소를 가리키는 참조를 넘긴다. 재할당이 여러 번 일어난다
	for (int i = 0; i < 300; ++i)
	{
		const std::string& value = map.begin()->GetValue();
		map.Add(std::to_string(i), value);
	}
	for (const auto& [key, value] : map) CHECK(value == "a value that does not fit in the small buffer");

	// 값에 있는 문자열을 키로 넣는 경우
	HashMap<std::string, std::string> chain;
	chain.Add("start", "a long string number 0, longer than the small buffer");
	for (int i = 0; i < 100; ++i)
	{
		const std::string& key = (chain.end() - 1)->GetValue();
		CHECK(chain.Emplace(key, "a long string number " + std::to_string(i + 1) + ", longer than the small buffer").isAdded);
	}
	CHECK(chain.Size() == 101);
	CHECK(chain.Contains("a long string number 57, longer than the small buffer"));
}

TEST(HashMap, SelfReferenceAssign)
{
	HashMap<int, std::string> map = { { 1, "a value that does not fit in the small buffer" }, { 2, "b" } };
	map.AddOrAssign(2, map[1]);
	CHECK(map[1] == map[2]);
	map.AddOrAssign(1, map[1]);
	CHECK(map[1] == map[2]);
}

// ---------------------------------------------------------------- 특별한 타입

TEST(HashMap, MoveOnlyValue)
{
	HashMap<int, DreamSTL::UniquePtr<int>> map;
	for (int i = 0; i < 100; ++i) map.Add(i, DreamSTL::MakeUnique<int>(i));
	map[200] = DreamSTL::MakeUnique<int>(200);
	map.AddOrAssign(5, DreamSTL::MakeUnique<int>(55));
	CHECK(map[300].Get() == nullptr);

	CHECK(map.Remove(0));
	CHECK(*map[99] == 99 && *map[200] == 200 && *map[5] == 55);

	HashMap<int, DreamSTL::UniquePtr<int>> moved = std::move(map);
	CHECK(map.IsEmpty() && !map.Contains(1));
	CHECK(*moved[42] == 42);
	map.Add(1, DreamSTL::MakeUnique<int>(1));   // 이동된 뒤에도 다시 쓸 수 있다
	CHECK(*map[1] == 1);
}

TEST(HashMap, MoveOnlyKey)
{
	HashMap<std::unique_ptr<int>, int> map;
	std::vector<int*> keys;
	for (int i = 0; i < 100; ++i)
	{
		auto key = std::make_unique<int>(i);
		keys.push_back(key.get());
		map.Add(std::move(key), i);
	}
	int sum = 0;
	for (auto& [key, value] : map)
	{
		CHECK(*key == value);
		sum += value;
	}
	CHECK(sum == 4950);

	map.RemoveAt(map.begin());
	CHECK(map.Size() == 99);
	CHECK(map.begin()->GetKey().get() == keys.back());
}

TEST(HashMap, FailedAddDoesNotConsumeArguments)
{
	HashMap<std::string, std::unique_ptr<int>> map;
	map.Add("key", std::make_unique<int>(1));

	std::string key = "key";
	auto value = std::make_unique<int>(2);
	CHECK(!map.Add(std::move(key), std::move(value)).isAdded);
	CHECK(key == "key");
	CHECK(value != nullptr);
}

TEST(HashMap, ValueWithoutDefaultConstructor)
{
	HashMap<int, NoDefault> map;
	CHECK(map.Emplace(1, 2, 3).isAdded);
	CHECK(!map.Emplace(1, 4, 5).isAdded);
	CHECK(map.Add(2, NoDefault(1, 1)).isAdded);
	CHECK(map.Find(1)->GetValue().sum == 5);

	HashMap<int, NotAssignable> constants;
	for (int i = 0; i < 50; ++i) constants.Add(i, NotAssignable{ i });
	CHECK(constants.Remove(0));
	CHECK(constants.Find(49)->GetValue().value == 49);
}

TEST(HashMap, OverAlignedValue)
{
	HashMap<int, OverAligned> map;
	for (int i = 0; i < 100; ++i) map[i].value = i;
	for (auto& [key, value] : map)
	{
		CHECK(IsAligned(&value, 64));
		CHECK(value.value == key);
	}
}

// ---------------------------------------------------------------- 복사 / 이동 / 비교

TEST(HashMap, EqualityIgnoresOrder)
{
	HashMap<int, int> a, b;
	for (int i = 0; i < 100; ++i) a.Add(i, i);
	for (int i = 99; i >= 0; --i) b.Add(i, i);
	CHECK(a == b);
	b[5] = 0;
	CHECK(a != b);
	b.Remove(5);
	CHECK(a != b);
	b.Add(500, 5);
	CHECK(a != b);
}

TEST(HashMap, SwapAndSelfAssign)
{
	HashMap<int, int> a = { { 1, 1 } }, b = { { 2, 2 }, { 3, 3 } };
	a.Swap(b);
	CHECK(a.Size() == 2 && a[3] == 3);
	CHECK(b.Size() == 1 && b[1] == 1);

	const auto& same = a;
	a = same;
	CHECK(a.Size() == 2 && a.Contains(2));
	a = {};
	CHECK(a.IsEmpty() && !a.Contains(2));
}

TEST(HashMap, StatefulAllocator)
{
	using Map = HashMap<std::string, int, std::hash<std::string>, std::equal_to<std::string>, TrackingAllocator>;
	AllocationStats first, second;
	{
		Map a(TrackingAllocator{ &first });
		Map b(TrackingAllocator{ &second });
		for (int i = 0; i < 100; ++i) a.Add(std::to_string(i), i);
		for (int i = 0; i < 10; ++i) b.Add(std::to_string(i), i);
		CHECK(first.liveBlocks == 3 && second.liveBlocks == 3);   // 원소, 표, 저장한 해시

		Map copy = a;                       // 복사하면 같은 할당자를 쓴다
		CHECK(copy.GetAllocator().stats == &first);
		CHECK(first.liveBlocks == 6);

		b = std::move(a);                   // 옛 메모리는 second로, 가져온 메모리는 first로 해제되어야 한다
		CHECK(second.liveBlocks == 0);
		CHECK(b.GetAllocator().stats == &first);
		CHECK(b.Size() == 100);

		Map c(TrackingAllocator{ &second });
		c.Add("c", 1);
		c.Swap(b);
		CHECK(c.Size() == 100 && b.Size() == 1);
	}
	CHECK(first.liveBlocks == 0 && first.liveBytes == 0);
	CHECK(second.liveBlocks == 0 && second.liveBytes == 0);
}

TEST(HashMap, StatefulHashAndEqual)
{
	struct ModuloHash { int modulo; std::size_t operator()(int _value) const { return static_cast<std::size_t>(_value % modulo); } };
	struct ModuloEqual { int modulo; bool operator()(int _a, int _b) const { return _a % modulo == _b % modulo; } };

	HashMap<int, int, ModuloHash, ModuloEqual> map(ModuloHash{ 10 }, ModuloEqual{ 10 });
	CHECK(map.Add(3, 1).isAdded);
	CHECK(!map.Add(13, 2).isAdded);
	auto copy = map;
	CHECK(copy.Contains(23));
}

// ---------------------------------------------------------------- 저장한 해시

static_assert(sizeof(HashMap<int, int>) < sizeof(HashMap<ClassKey, int, ClassKeyHash>));   // 정수 키는 저장하지 않으므로 공간도 쓰지 않는다

TEST(HashMap, ClassKeyIsHashedOncePerCall)
{
	HashMap<ClassKey, int, ClassKeyHash> map;
	ClassKeyHash::calls = 0;
	for (int i = 0; i < 1000; ++i) map.Add(i, i);
	CHECK(ClassKeyHash::calls == 1000);     // 표가 커질 때 다시 계산하지 않는다

	auto copy = map;
	map.Reserve(5000);
	CHECK(ClassKeyHash::calls == 1000);

	for (int i = 0; i < 1000; i += 2) CHECK(map.Remove(i));
	CHECK(ClassKeyHash::calls == 1500);     // 자리를 옮긴 마지막 원소의 해시도 저장된 값을 쓴다

	while (!map.IsEmpty()) map.RemoveAt(map.begin());
	CHECK(ClassKeyHash::calls == 1500);

	for (int i = 0; i < 1000; ++i) CHECK(copy.Contains(i));
}

// ---------------------------------------------------------------- 해시 품질

TEST(HashMap, SameHashForEveryKey)
{
	HashMap<int, int, SameHash> map;
	for (int i = 0; i < 1000; ++i) CHECK(map.Add(i, i).isAdded);
	for (int i = 0; i < 1000; ++i) CHECK(!map.Add(i, 0).isAdded);
	CHECK(!map.Contains(1000));
	for (int i = 0; i < 1000; i += 2) CHECK(map.Remove(i));
	for (int i = 0; i < 1000; ++i) CHECK(map.Contains(i) == (i % 2 == 1));
	for (const auto& [key, value] : map) CHECK(key == value);
}

// 해시가 겹치는 정도를 바꿔 가며, 네 칸씩 찾다가 다음 묶음이나 표의 끝으로 넘어가는 경우를 모두 지난다
TEST(HashMap, FindWithCollisions)
{
	struct GroupHash { int groups; std::size_t operator()(int _value) const { return static_cast<std::size_t>(_value % groups); } };
	bool correct = true;

	for (int groups = 1; groups <= 40; ++groups)
	{
		HashMap<int, int, GroupHash> map(GroupHash{ groups }, {});
		for (int count = 0; count < 100; ++count)
		{
			map.Add(count, count * 3);
			for (int key = 0; key <= count; ++key)
			{
				const auto found = map.Find(key);
				correct = correct && found != map.end() && found->GetKey() == key && found->GetValue() == key * 3;
			}
			for (int key = count + 1; key < count + 1 + groups; ++key)
				correct = correct && !map.Contains(key);
		}
		for (int key = 0; key < 100; key += 2)
			correct = correct && map.Remove(key);
		for (int key = 0; key < 100; ++key)
			correct = correct && map.Contains(key) == (key % 2 == 1);
	}
	CHECK(correct);
}

TEST(HashMap, IdentityHashIsSpread)
{
	// 아래 비트나 위 비트가 전부 같은 키. 섞지 않으면 한 자리에 몰려 비교 횟수가 폭발한다
	static int comparisons;
	struct CountingEqual { bool operator()(std::uint64_t _a, std::uint64_t _b) const { ++comparisons; return _a == _b; } };

	for (int shift : { 0, 4, 12, 20, 32, 40, 48 })
	{
		HashMap<std::uint64_t, int, IdentityHash, CountingEqual> map;
		comparisons = 0;
		for (std::uint64_t i = 0; i < 10000; ++i) map.Add(i << shift, 0);
		CHECK(map.Size() == 10000);
		CHECK(comparisons < 2000);          // 넣기만 했으므로 비교는 해시 조각이 우연히 같을 때뿐

		comparisons = 0;
		for (std::uint64_t i = 0; i < 10000; ++i) CHECK(map.Contains(i << shift));
		CHECK(comparisons < 12000);
	}
}

// ---------------------------------------------------------------- 무작위 비교

TEST(HashMap, RandomAgainstUnorderedMap)
{
	RunRandomTest<HashMap<int, int>>(100000, 5000, 0x12345678u);
	RunRandomTest<HashMap<int, int>>(100000, 50, 0x9ABCDEF1u);       // 같은 키를 자주 넣고 지운다
}

TEST(HashMap, RandomWithStoredHash)
{
	RunRandomTest<HashMap<ClassKey, int, ClassKeyHash>>(100000, 5000, 0x12345678u);
	RunRandomTest<HashMap<ClassKey, int, ClassKeyHash>>(100000, 50, 0x9ABCDEF1u);
}

TEST(HashMap, RandomWithSameHash)
{
	RunRandomTest<HashMap<ClassKey, int, SameHash>>(30000, 200, 0xCAFEBABEu);
	RunRandomTest<HashMap<int, int, SameHash>>(30000, 200, 0xCAFEBABEu);
}
