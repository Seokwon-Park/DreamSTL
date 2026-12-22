// Tests/Source/SortTests.cpp
#include <algorithm>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "DreamSTL/Algorithm.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	// std::sort의 결과와 같은지 비교
	template<typename T, typename Compare = std::less<>>
	bool MatchesStdSort(std::vector<T> _values, Compare _compare = {})
	{
		std::vector<T> expected = _values;
		std::sort(expected.begin(), expected.end(), _compare);
		DreamSTL::Sort(_values.data(), _values.data() + _values.size(), _compare);
		return _values == expected;
	}

	// 크기와 모양을 바꿔가며 만든 입력. 퀵소트가 약한 모양을 포함한다.
	std::vector<std::vector<int>> MakePatterns()
	{
		std::mt19937 random(12345);
		std::vector<std::vector<int>> patterns;
		for (int n : { 2, 15, 16, 17, 18, 33, 100, 1000, 5000 })
		{
			std::vector<int> shuffled, sorted, reversed, equal, few, organ, nearly;
			for (int i = 0; i < n; ++i)
			{
				shuffled.push_back(static_cast<int>(random()));
				sorted.push_back(i);
				reversed.push_back(n - i);
				equal.push_back(7);
				few.push_back(static_cast<int>(random() % 3));
				organ.push_back(i < n / 2 ? i : n - i);
				nearly.push_back(i);
			}
			std::swap(nearly.front(), nearly.back());
			for (auto& p : { shuffled, sorted, reversed, equal, few, organ, nearly }) patterns.push_back(p);
		}
		return patterns;
	}
}

TEST(Sort, EveryOrderOfSmallArrays)
{
	// 길이 0~7의 모든 순열. 중복이 있는 경우도 함께 검사한다.
	bool ok = true;
	for (int n = 0; n <= 7; ++n)
	{
		std::vector<int> order;
		for (int i = 0; i < n; ++i) order.push_back(i);
		do
		{
			ok = ok && MatchesStdSort(order);
			std::vector<int> duplicated = order;
			for (int& x : duplicated) x /= 2;
			ok = ok && MatchesStdSort(duplicated);
		} while (std::next_permutation(order.begin(), order.end()));
	}
	CHECK(ok);
}

TEST(Sort, Patterns)
{
	bool ascending = true, descending = true;
	for (const std::vector<int>& p : MakePatterns())
	{
		ascending = ascending && MatchesStdSort(p);
		descending = descending && MatchesStdSort(p, std::greater<>());
	}
	CHECK(ascending);
	CHECK(descending);
}

TEST(Sort, HeapSortAlone)
{
	// 평소에는 거의 실행되지 않으므로 직접 불러서 검사한다
	bool ok = true;
	std::less<> less;
	for (std::vector<int> p : MakePatterns())
	{
		std::vector<int> expected = p;
		std::sort(expected.begin(), expected.end());
		DreamSTL::Detail::HeapSort(p.data(), p.data() + p.size(), less);
		ok = ok && p == expected;
	}
	CHECK(ok);
}

TEST(Sort, WorstCaseStaysFast)
{
	// 비교할 때마다 퀵소트에 가장 불리하게 값을 정하는 비교 함수 (McIlroy, "A Killer Adversary for Quicksort").
	// 힙 정렬로 넘어가지 않으면 비교 횟수가 n^2에 비례해 늘어난다.
	const int n = 4096;
	const int unset = n;
	std::vector<int> value(static_cast<std::size_t>(n), unset), items;
	for (int i = 0; i < n; ++i) items.push_back(i);

	int next = 0, candidate = 0;
	long long comparisons = 0;
	auto at = [&](int _i) -> int& { return value[static_cast<std::size_t>(_i)]; };
	auto adversary = [&](int _a, int _b)
	{
		++comparisons;
		if (at(_a) == unset && at(_b) == unset)
			at(_a == candidate ? _a : _b) = next++;
		if (at(_a) == unset) candidate = _a;
		else if (at(_b) == unset) candidate = _b;
		return at(_a) < at(_b);
	};
	DreamSTL::Sort(items.data(), items.data() + n, adversary);

	CHECK(std::is_sorted(items.begin(), items.end(), [&](int _a, int _b) { return at(_a) < at(_b); }));
	CHECK(comparisons < 300'000);     // n^2 / 4는 약 420만
}

TEST(Sort, NonTrivialLifetime)
{
	LifetimeScope scope;
	std::mt19937 random(1);
	std::vector<LifetimeCounter> values;
	values.reserve(500);
	for (int i = 0; i < 500; ++i) values.emplace_back(static_cast<int>(random() % 1000));
	const int copied = LifetimeCounter::copied;

	DreamSTL::Sort(values.data(), values.data() + values.size());
	CHECK(std::is_sorted(values.begin(), values.end()));
	CHECK(values.front().value >= 0);                   // 이동되고 남은 빈 껍데기(-1)가 없어야 함
	CHECK(LifetimeCounter::alive == 500);
	CHECK(LifetimeCounter::copied == copied);           // 복사 없이 이동만
}

TEST(Sort, MoveOnlyAndString)
{
	std::mt19937 random(2);
	std::vector<std::unique_ptr<int>> pointers;
	std::vector<std::string> strings;
	for (int i = 0; i < 300; ++i)
	{
		pointers.push_back(std::make_unique<int>(static_cast<int>(random() % 100)));
		strings.push_back(std::string(20, 'x') + std::to_string(random() % 1000));
	}
	auto less = [](const std::unique_ptr<int>& _a, const std::unique_ptr<int>& _b) { return *_a < *_b; };
	DreamSTL::Sort(pointers.data(), pointers.data() + pointers.size(), less);
	CHECK(std::is_sorted(pointers.begin(), pointers.end(), less));
	CHECK(MatchesStdSort(strings));
}

TEST(Sort, EmptyRange)
{
	int* null = nullptr;
	DreamSTL::Sort(null, null);
	CHECK(true);
}
