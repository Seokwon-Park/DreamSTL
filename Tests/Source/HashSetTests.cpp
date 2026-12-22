// Tests/Source/HashSetTests.cpp
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_set>

#include "DreamSTL/HashSet.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::HashSet;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	struct SetLifetimeHash
	{
		std::size_t operator()(const LifetimeCounter& _value) const { return std::hash<int>()(_value.value); }
	};

	struct SetSameHash
	{
		std::size_t operator()(int) const { return 0; }
	};

	template<typename Set>
	void RunRandomSetTest(int _operations, std::uint32_t _keyRange)
	{
		Set set;
		std::unordered_set<int> reference;
		std::uint32_t state = 0x2468ACE1u;

		for (int i = 0; i < _operations; ++i)
		{
			state = state * 1664525u + 1013904223u;
			const int key = static_cast<int>((state >> 8) % _keyRange);
			switch ((state >> 28) % 4)
			{
			case 0: case 1:
				REQUIRE(set.Add(key).isAdded == reference.insert(key).second);
				break;
			case 2:
				REQUIRE(set.Remove(key) == (reference.erase(key) == 1));
				break;
			default:
				REQUIRE(set.Contains(key) == reference.contains(key));
				break;
			}
			REQUIRE(set.Size() == reference.size());
		}

		std::size_t visited = 0;
		for (int key : set)
		{
			CHECK(reference.contains(key));
			++visited;
		}
		CHECK(visited == reference.size());
	}
}

static_assert(std::is_same_v<decltype(*HashSet<int>().begin()), const int&>);   // 키는 바꿀 수 없다

TEST(HashSet, AddRemoveContains)
{
	HashSet<std::string> set;
	CHECK(set.IsEmpty() && !set.Contains("a") && set.Find("a") == set.end());

	auto [iterator, isAdded] = set.Add("a");
	CHECK(isAdded && *iterator == "a");
	CHECK(!set.Add("a").isAdded);
	CHECK(set.Emplace(3, 'b').isAdded);      // std::string(3, 'b')
	CHECK(set.Contains("bbb") && set.Size() == 2);
	CHECK(*set.Find("bbb") == "bbb");

	CHECK(set.Remove("a"));
	CHECK(!set.Remove("a"));
	CHECK(set.Size() == 1);
	set.Clear();
	CHECK(set.IsEmpty() && !set.Contains("bbb"));
}

TEST(HashSet, InitializerListAndEquality)
{
	const HashSet<int> a = { 1, 2, 3, 2 };
	const HashSet<int> b = { 3, 2, 1 };
	CHECK(a.Size() == 3);
	CHECK(a == b);
	CHECK(a != (HashSet<int>{ 1, 2, 4 }));
	CHECK(a != (HashSet<int>{ 1, 2 }));
}

TEST(HashSet, RemoveAtVisitsEachOnce)
{
	HashSet<int> set;
	for (int i = 0; i < 500; ++i) set.Add(i);

	int sum = 0;
	for (auto it = set.begin(); it != set.end();)
	{
		sum += *it;
		if (*it % 2 == 0) it = set.RemoveAt(it);
		else ++it;
	}
	CHECK(sum == 499 * 500 / 2);
	CHECK(set.Size() == 250);
	for (int i = 0; i < 500; ++i) CHECK(set.Contains(i) == (i % 2 == 1));
}

TEST(HashSet, NoLeak)
{
	LifetimeScope scope;
	HashSet<LifetimeCounter, SetLifetimeHash> set;
	for (int i = 0; i < 200; ++i) set.Add(i);
	CHECK(!set.Add(*set.begin()).isAdded);
	for (int i = 0; i < 200; i += 2) CHECK(set.Remove(i));

	auto copy = set;
	CHECK(copy == set);
	auto moved = std::move(set);
	CHECK(set.IsEmpty() && moved.Size() == 100);
	moved.Swap(copy);
	CHECK(moved == copy);
	CHECK(moved.Remove(*moved.begin()));     // 지울 원소를 가리키는 참조를 넘긴다
	CHECK(moved.Size() == 99);
}

TEST(HashSet, MoveOnlyKey)
{
	HashSet<std::unique_ptr<int>> set;
	for (int i = 0; i < 50; ++i) set.Add(std::make_unique<int>(i));
	CHECK(set.Size() == 50);
	set.RemoveAt(set.begin());

	int sum = 0;
	for (const auto& key : set) sum += *key;
	CHECK(sum == 49 * 50 / 2);
}

TEST(HashSet, ReserveKeepsAddresses)
{
	HashSet<int> set;
	set.Reserve(300);
	const int* first = &*set.Add(0).iterator;
	for (int i = 1; i < 300; ++i) set.Add(i);
	CHECK(first == &*set.Find(0));
}

TEST(HashSet, RandomAgainstUnorderedSet)
{
	RunRandomSetTest<HashSet<int>>(100000, 3000);
	RunRandomSetTest<HashSet<int, SetSameHash>>(20000, 100);
}
