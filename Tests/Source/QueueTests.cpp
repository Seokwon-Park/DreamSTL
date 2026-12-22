// Tests/Source/QueueTests.cpp
#ifdef _MSC_VER
	#pragma warning(disable : 4324) // 정렬용 패딩 경고. OverAligned 테스트에서 일부러 만든다
#endif

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <queue>
#include <random>
#include <string>
#include <utility>

#include "DreamSTL/HashMap.h"
#include "DreamSTL/Queue.h"
#include "LifetimeCounter.h"
#include "TestFramework.h"

using DreamSTL::Queue;
using DreamSTL::Test::LifetimeCounter;
using DreamSTL::Test::LifetimeScope;

namespace
{
	// 할당과 해제의 횟수, 바이트 수가 맞는지 세는 할당자
	struct CountingAllocator : DreamSTL::DefaultAllocator
	{
		static inline int allocations = 0;
		static inline int liveBlocks = 0;
		static inline long long liveBytes = 0;

		static void Reset() { allocations = 0; liveBlocks = 0; liveBytes = 0; }

		[[nodiscard]] void* Allocate(std::size_t _bytes, std::size_t _alignment)
		{
			++allocations;
			++liveBlocks;
			liveBytes += static_cast<long long>(_bytes);
			return DefaultAllocator::Allocate(_bytes, _alignment);
		}

		void Deallocate(void* _ptr, std::size_t _bytes, std::size_t _alignment) noexcept
		{
			--liveBlocks;
			liveBytes -= static_cast<long long>(_bytes);
			DefaultAllocator::Deallocate(_ptr, _bytes, _alignment);
		}
	};

	// 맨 앞이 버퍼 중간에 오고 끝에서 접힌 큐: 2, 3, 4, 5 (용량 4, head 2)
	template<typename T>
	Queue<T> MakeWrapped()
	{
		Queue<T> queue;
		for (int i = 0; i < 4; ++i) queue.Emplace(i);
		queue.Dequeue();
		queue.Dequeue();
		queue.Emplace(4);
		queue.Emplace(5);
		return queue;
	}
}

TEST(Queue, DefaultIsEmpty)
{
	CountingAllocator::Reset();
	{
		Queue<int, CountingAllocator> queue;
		CHECK(queue.IsEmpty());
		CHECK(queue.Size() == 0);
		CHECK(queue.Capacity() == 0);
		queue.Clear();
	}
	CHECK(CountingAllocator::allocations == 0);
}

TEST(Queue, FirstInFirstOut)
{
	Queue<int> queue;
	for (int i = 0; i < 100; ++i)
	{
		CHECK(queue.Enqueue(i) == i);
		CHECK(queue.First() == 0);
		CHECK(queue.Last() == i);
	}
	CHECK(queue.Size() == 100);
	for (int i = 0; i < 100; ++i) CHECK(queue.Dequeue() == i);
	CHECK(queue.IsEmpty());
}

TEST(Queue, WrapsWithoutGrowing)
{
	CountingAllocator::Reset();
	{
		Queue<int, CountingAllocator> queue;
		for (int i = 0; i < 3; ++i) queue.Enqueue(i);
		// 버퍼를 여러 바퀴 돌아도 용량 안이면 다시 할당하지 않는다
		for (int i = 3; i < 1000; ++i)
		{
			queue.Enqueue(i);
			CHECK(queue.Last() == i);
			CHECK(queue.Dequeue() == i - 3);
		}
		CHECK(queue.Capacity() == 4);
		CHECK(CountingAllocator::allocations == 1);
	}
	CHECK(CountingAllocator::liveBlocks == 0);
	CHECK(CountingAllocator::liveBytes == 0);
}

TEST(Queue, GrowsWhileWrapped)
{
	LifetimeScope scope;
	Queue<int> numbers = MakeWrapped<int>();
	Queue<LifetimeCounter> objects = MakeWrapped<LifetimeCounter>();
	numbers.Enqueue(6);
	objects.Emplace(6);
	CHECK(numbers.Capacity() == 8);
	CHECK(objects.Capacity() == 8);
	for (int i = 2; i <= 6; ++i)
	{
		CHECK(numbers.Dequeue() == i);
		CHECK(objects.Dequeue() == i);
	}
	CHECK(numbers.IsEmpty() && objects.IsEmpty());
}

TEST(Queue, ReserveRoundsUp)
{
	CountingAllocator::Reset();
	Queue<int, CountingAllocator> queue;
	queue.Reserve(0);
	CHECK(queue.Capacity() == 0);
	queue.Reserve(1);
	CHECK(queue.Capacity() == 4);
	queue.Reserve(5);
	CHECK(queue.Capacity() == 8);
	queue.Reserve(8);
	CHECK(queue.Capacity() == 8);
	queue.Reserve(1000);
	CHECK(queue.Capacity() == 1024);

	const int allocations = CountingAllocator::allocations;
	for (int i = 0; i < 1024; ++i) queue.Enqueue(i);
	CHECK(CountingAllocator::allocations == allocations);
}

TEST(Queue, ReserveKeepsWrappedOrder)
{
	LifetimeScope scope;
	Queue<LifetimeCounter> queue = MakeWrapped<LifetimeCounter>();
	queue.Reserve(100);
	CHECK(queue.Size() == 4);
	for (int i = 2; i <= 5; ++i) CHECK(queue.Dequeue() == i);
}

TEST(Queue, EnqueueOwnElement)
{
	// 버퍼가 커지는 순간에 자기 원소를 넣는다. 접힌 상태까지 포함
	Queue<std::string> queue;
	const std::string text(100, 'a');
	for (int i = 0; i < 4; ++i) queue.Enqueue(text + std::to_string(i));
	queue.Dequeue();
	queue.Enqueue(text + "4");
	REQUIRE(queue.Size() == queue.Capacity());
	queue.Enqueue(queue.First());
	CHECK(queue.Last() == text + "1");
	CHECK(queue.First() == text + "1");

	while (queue.Size() < queue.Capacity()) queue.Enqueue("x");
	queue.Enqueue(std::move(queue.Last()));
	CHECK(queue.Last() == "x");
}

TEST(Queue, DequeueDestroysOnce)
{
	LifetimeScope scope;
	Queue<LifetimeCounter> queue;
	for (int i = 0; i < 4; ++i) queue.Emplace(i);
	CHECK(LifetimeCounter::copied == 0);
	CHECK(LifetimeCounter::moved == 0);

	{
		LifetimeCounter value = queue.Dequeue();
		CHECK(value == 0);
		CHECK(LifetimeCounter::alive == 4);   // 큐에 3개 + value
	}
	queue.Dequeue();                          // 받지 않아도 파괴된다
	CHECK(LifetimeCounter::alive == 2);
	CHECK(LifetimeCounter::copied == 0);
}

TEST(Queue, ClearKeepsCapacity)
{
	LifetimeScope scope;
	Queue<LifetimeCounter> queue = MakeWrapped<LifetimeCounter>();
	queue.Clear();
	CHECK(queue.IsEmpty());
	CHECK(queue.Capacity() == 4);
	CHECK(LifetimeCounter::alive == 0);
	queue.Emplace(7);
	CHECK(queue.First() == 7);
	CHECK(queue.Last() == 7);
}

TEST(Queue, Copy)
{
	LifetimeScope scope;
	Queue<LifetimeCounter> original = MakeWrapped<LifetimeCounter>();
	Queue<LifetimeCounter> copy(original);
	CHECK(copy.Dequeue() == 2);
	CHECK(original.Size() == 4);
	CHECK(original.First() == 2);

	Queue<LifetimeCounter> assigned;
	assigned.Emplace(99);
	assigned = original;
	Queue<LifetimeCounter>& self = assigned;
	assigned = self;
	CHECK(assigned.Size() == 4);
	for (int i = 2; i <= 5; ++i) CHECK(assigned.Dequeue() == i);

	Queue<LifetimeCounter> empty;
	original = empty;
	CHECK(original.IsEmpty());
}

TEST(Queue, Move)
{
	LifetimeScope scope;
	Queue<LifetimeCounter> original = MakeWrapped<LifetimeCounter>();
	const int moved = LifetimeCounter::moved;
	Queue<LifetimeCounter> target(std::move(original));
	CHECK(original.IsEmpty());
	CHECK(original.Capacity() == 0);
	CHECK(target.Size() == 4);

	Queue<LifetimeCounter> assigned;
	assigned.Emplace(99);
	assigned = std::move(target);
	Queue<LifetimeCounter>& self = assigned;
	assigned = std::move(self);
	CHECK(LifetimeCounter::moved == moved);   // 원소는 하나도 움직이지 않는다
	CHECK(assigned.Size() == 4);
	CHECK(assigned.First() == 2 && assigned.Last() == 5);

	original.Emplace(1);                      // 이동된 큐도 다시 쓸 수 있다
	CHECK(original.Dequeue() == 1);

	assigned = {};                            // 엔진에서 큐를 비울 때 쓰는 방식
	CHECK(assigned.IsEmpty());
}

TEST(Queue, Swap)
{
	Queue<int> a = MakeWrapped<int>();
	Queue<int> b;
	b.Enqueue(100);
	a.Swap(b);
	CHECK(a.Size() == 1 && a.First() == 100);
	CHECK(b.Size() == 4 && b.First() == 2 && b.Last() == 5);
}

TEST(Queue, MoveOnly)
{
	Queue<std::unique_ptr<int>> queue;
	for (int i = 0; i < 20; ++i) queue.Enqueue(std::make_unique<int>(i));
	Queue<std::unique_ptr<int>> moved = std::move(queue);
	for (int i = 0; i < 20; ++i) CHECK(*moved.Dequeue() == i);
}

TEST(Queue, OverAligned)
{
	struct alignas(64) Block { int value; };
	Queue<Block> queue;
	for (int i = 0; i < 20; ++i)
	{
		Block& block = queue.Enqueue({ i });
		CHECK(reinterpret_cast<std::uintptr_t>(&block) % 64 == 0);
	}
	for (int i = 0; i < 20; ++i) CHECK(queue.Dequeue().value == i);
}

TEST(Queue, CommandCanEnqueue)
{
	// 실행 중인 명령이 같은 큐에 명령을 넣어 버퍼가 커져도 안전해야 한다
	Queue<std::function<void()>> queue;
	int executed = 0;
	const std::string longText(100, 'z');
	queue.Enqueue([&queue, &executed, longText]()
		{
			for (int i = 0; i < 50; ++i) queue.Enqueue([&executed]() { ++executed; });
			CHECK(longText.size() == 100);
			++executed;
		});
	while (!queue.IsEmpty())
	{
		std::function<void()> command = queue.Dequeue();
		command();
	}
	CHECK(executed == 51);
}

TEST(Queue, InsideHashMap)
{
	// 엔진의 리소스 풀과 같은 모양: 키마다 이동 전용 원소의 큐
	DreamSTL::HashMap<int, Queue<std::unique_ptr<int>>> map;
	for (int i = 0; i < 300; ++i) map[i % 30].Enqueue(std::make_unique<int>(i));
	for (int i = 0; i < 300; ++i) CHECK(*map[i % 30].Dequeue() == i);
	for (auto& [key, queue] : map) CHECK(queue.IsEmpty());
}

TEST(Queue, RandomAgainstStd)
{
	LifetimeScope scope;
	std::mt19937 random(12345);
	Queue<LifetimeCounter> queue;
	Queue<int> numbers;
	std::queue<int> expected;

	for (int step = 0; step < 50000; ++step)
	{
		const unsigned action = random() % 1000;
		// 넣기가 많은 구간과 빼기가 많은 구간을 번갈아 크기를 크게 흔든다
		const unsigned enqueueChance = (step / 500) % 2 == 0 ? 650u : 340u;
		if (action < enqueueChance)
		{
			queue.Emplace(step);
			numbers.Enqueue(step);
			expected.push(step);
		}
		else if (action < 995)
		{
			if (expected.empty()) continue;
			CHECK(queue.Dequeue() == expected.front());
			CHECK(numbers.Dequeue() == expected.front());
			expected.pop();
		}
		else if (action < 998)
		{
			const unsigned count = static_cast<unsigned>(expected.size()) + random() % 50;
			queue.Reserve(count);
			numbers.Reserve(count);
		}
		else if (action == 998)
		{
			Queue<LifetimeCounter> copy(queue);
			queue = std::move(copy);
			numbers = Queue<int>(numbers);
		}
		else if (random() % 10 == 0)
		{
			queue.Clear();
			numbers.Clear();
			expected = {};
		}

		CHECK(queue.Size() == expected.size());
		CHECK(numbers.Size() == expected.size());
		if (!expected.empty())
		{
			CHECK(queue.First() == expected.front() && queue.Last() == expected.back());
			CHECK(numbers.First() == expected.front() && numbers.Last() == expected.back());
		}
	}
	CHECK(LifetimeCounter::alive == static_cast<int>(expected.size()));
}
