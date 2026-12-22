// Tests/Source/LifetimeCounter.h
// 컨테이너가 원소를 "정확히 생성한 만큼 파괴하는지" 확인하는 테스트용 타입.
//
// 잡아내는 버그
//   - 누수: 생성만 하고 소멸자를 안 부름          -> LifetimeScope 끝에서 alive != 0
//   - 이중 파괴: 같은 원소의 소멸자를 두 번 부름    -> 소멸자 안 CHECK 실패
//   - 파괴된 원소 사용: 이미 파괴된 걸 복사/이동/대입 -> 복사/이동 안 CHECK 실패
//   - 생성 안 된 메모리 사용: placement new 없이 대입 -> 대입 안 CHECK 실패 (대부분)
//   - 바이트 복사(memcpy/memmove)로 옮겨짐         -> self != this 로 CHECK 실패
//     (non-trivial 타입을 memmove하면 안 되는데, 이 타입은 그걸 잡아낸다)
//
// int 같은 trivially copyable 타입은 memcpy 경로를 타므로,
// 이 타입(non-trivial)으로 "원소를 하나씩 옮기는 경로"를 따로 테스트해야 한다.
#pragma once
#include "TestFramework.h"

namespace DreamSTL::Test
{
	class LifetimeCounter
	{
	public:
		// 전체 통계 (LifetimeScope가 테스트 시작 때 0으로 초기화)
		static inline int alive = 0;          // 지금 살아 있는 객체 수
		static inline int constructed = 0;    // 기본/값 생성
		static inline int copied = 0;         // 복사 생성
		static inline int moved = 0;          // 이동 생성
		static inline int copyAssigned = 0;
		static inline int moveAssigned = 0;
		static inline int destroyed = 0;

		static void ResetCounters()
		{
			alive = constructed = copied = moved = copyAssigned = moveAssigned = destroyed = 0;
		}

	public:
		LifetimeCounter() : LifetimeCounter(0) {}

		LifetimeCounter(int _value) : value(_value), self(this), state(AliveMark)
		{
			++alive;
			++constructed;
		}

		LifetimeCounter(const LifetimeCounter& _other) : value(_other.value), self(this), state(AliveMark)
		{
			CHECK(_other.state == AliveMark); // 파괴된 객체를 복사하려 함
			CHECK(_other.self == &_other);    // 바이트 복사로 옮겨진 객체
			++alive;
			++copied;
		}

		LifetimeCounter(LifetimeCounter&& _other) noexcept : value(_other.value), self(this), state(AliveMark)
		{
			CHECK(_other.state == AliveMark); // 파괴된 객체에서 이동하려 함
			CHECK(_other.self == &_other);
			_other.value = MovedFromValue;
			++alive;
			++moved;
		}

		LifetimeCounter& operator=(const LifetimeCounter& _other)
		{
			CHECK(state == AliveMark);        // 생성 안 된(또는 파괴된) 곳에 대입
			CHECK(_other.state == AliveMark);
			CHECK(self == this && _other.self == &_other);
			value = _other.value;
			++copyAssigned;
			return *this;
		}

		LifetimeCounter& operator=(LifetimeCounter&& _other) noexcept
		{
			CHECK(state == AliveMark);
			CHECK(_other.state == AliveMark);
			CHECK(self == this && _other.self == &_other);
			if (this != &_other)
			{
				value = _other.value;
				_other.value = MovedFromValue;
			}
			++moveAssigned;
			return *this;
		}

		~LifetimeCounter()
		{
			CHECK(state == AliveMark);        // 이중 파괴
			CHECK(self == this);              // memcpy/memmove로 옮겨진 non-trivial 객체
			state = DeadMark;
			--alive;
			++destroyed;
		}

		bool operator==(const LifetimeCounter& _other) const { return value == _other.value; }
		bool operator==(int _value) const { return value == _value; }

		bool operator<(const LifetimeCounter& _other) const { return value < _other.value; }

	public:
		static constexpr int MovedFromValue = -1;

		int value;

	private:
		static constexpr unsigned AliveMark = 0xA11CEA11u;
		static constexpr unsigned DeadMark = 0xDEADDEADu;

		const LifetimeCounter* self;    // 생성될 때의 자기 주소. 바이트 복사되면 this와 달라진다
		unsigned state;
	};

	// 테스트 시작 때 통계를 초기화하고, 스코프가 끝날 때 "살아 있는 객체 0개"를 검사.
	//
	//   TEST(Array, NoLeak)
	//   {
	//       LifetimeScope scope;          // 반드시 컨테이너보다 먼저 선언
	//       Array<LifetimeCounter> a;     // a가 먼저 파괴되고, 그다음 scope가 검사
	//       ...
	//   }
	class LifetimeScope
	{
	public:
		LifetimeScope() { LifetimeCounter::ResetCounters(); }

		~LifetimeScope()
		{
			if (LifetimeCounter::alive != 0)
			{
				std::printf("    leak: alive = %d (constructed %d, copied %d, moved %d, destroyed %d)\n",
					LifetimeCounter::alive, LifetimeCounter::constructed, LifetimeCounter::copied,
					LifetimeCounter::moved, LifetimeCounter::destroyed);
			}
			CHECK(LifetimeCounter::alive == 0);
		}

		LifetimeScope(const LifetimeScope&) = delete;
		LifetimeScope& operator=(const LifetimeScope&) = delete;
	};
}
