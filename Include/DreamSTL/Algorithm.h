#pragma once
#include <bit>
#include <cstddef>
#include <cstring>
#include <functional>
#include <new>
#include <type_traits>
#include <utility>

#include "Core.h"
#include "Utility.h"

// SSE2는 모든 x64 CPU에 있으므로 실행 중에 지원 여부를 확인할 필요가 없다.
#if defined(_M_X64) || defined(__x86_64__)
	#define DS_HAS_SSE2 1
	#include <emmintrin.h>
#else
	#define DS_HAS_SSE2 0
#endif

namespace DreamSTL
{
	namespace Detail
	{
		// ==의 결과가 "모든 비트가 같다"와 항상 일치하는 타입만 true.
		// float은 제외: -0.0 == 0.0 은 비트가 다른데 true, NaN == NaN 은 비트가 같아도 false.
		// enum, 구조체도 제외: operator==를 직접 정의했을 수 있다.
		template<typename T>
		inline constexpr bool IsBitwiseComparable =
			(std::is_integral_v<T> || std::is_pointer_v<T>) &&
			(sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8);

		template<typename T>
		[[nodiscard]] const T* FindScalar(const T* _first, const T* _last, const T& _value)
		{
			for (; _first != _last; ++_first)
			{
				if (*_first == _value)
					return _first;
			}
			return _last;
		}

#if DS_HAS_SSE2
		// 16바이트 레지스터를 _value로 가득 채운다. int라면 [v, v, v, v]
		template<typename T>
		[[nodiscard]] inline __m128i Broadcast(const T& _value) noexcept
		{
			if constexpr (sizeof(T) == 1)      return _mm_set1_epi8(std::bit_cast<char>(_value));
			else if constexpr (sizeof(T) == 2) return _mm_set1_epi16(std::bit_cast<short>(_value));
			else if constexpr (sizeof(T) == 4) return _mm_set1_epi32(std::bit_cast<int>(_value));
			else                               return _mm_set1_epi64x(std::bit_cast<long long>(_value));
		}

		// _ptr부터 16바이트를 읽어 원소별로 비교한다. 같은 원소는 모든 비트가 1, 다르면 0
		template<typename T>
		[[nodiscard]] inline __m128i CompareBlock(const T* _ptr, __m128i _key) noexcept
		{
			const __m128i block = _mm_loadu_si128(reinterpret_cast<const __m128i*>(_ptr));

			if constexpr (sizeof(T) == 1)      return _mm_cmpeq_epi8(block, _key);
			else if constexpr (sizeof(T) == 2) return _mm_cmpeq_epi16(block, _key);
			else if constexpr (sizeof(T) == 4) return _mm_cmpeq_epi32(block, _key);
			else
			{
				// SSE2에는 8바이트 비교가 없다. 4바이트씩 비교한 뒤 위아래 절반이 모두 같은지 본다.
				const __m128i half = _mm_cmpeq_epi32(block, _key);
				return _mm_and_si128(half, _mm_shuffle_epi32(half, _MM_SHUFFLE(2, 3, 0, 1)));
			}
		}

		template<typename T>
		[[nodiscard]] const T* FindSse2(const T* _first, const T* _last, const T& _value) noexcept
		{
			constexpr std::ptrdiff_t PerBlock = 16 / sizeof(T);

			const __m128i key = Broadcast(_value);

			// 1단계: 64바이트(블록 4개)씩. 넷을 합쳐 이 안에 있는지만 먼저 확인한다.
			for (; _last - _first >= PerBlock * 4; _first += PerBlock * 4)
			{
				const __m128i r0 = CompareBlock(_first, key);
				const __m128i r1 = CompareBlock(_first + PerBlock, key);
				const __m128i r2 = CompareBlock(_first + PerBlock * 2, key);
				const __m128i r3 = CompareBlock(_first + PerBlock * 3, key);

				const __m128i any = _mm_or_si128(_mm_or_si128(r0, r1), _mm_or_si128(r2, r3));
				if (_mm_movemask_epi8(any) != 0)
				{
					// 이 64바이트 안에 있다. 바이트마다 1비트씩 모은 64비트 마스크에서 가장 앞의 1이 그 위치다.
					if constexpr (sizeof(T) == 4)
					{
						// 원소마다 16비트씩, 다시 8비트씩으로 줄여 마스크를 한 번만 뽑는다
						const __m128i packed = _mm_packs_epi16(_mm_packs_epi32(r0, r1), _mm_packs_epi32(r2, r3));
						return _first + std::countr_zero(static_cast<unsigned>(_mm_movemask_epi8(packed)));
					}
					else
					{
						const unsigned long long mask =
							static_cast<unsigned long long>(_mm_movemask_epi8(r0))
							| (static_cast<unsigned long long>(_mm_movemask_epi8(r1)) << 16)
							| (static_cast<unsigned long long>(_mm_movemask_epi8(r2)) << 32)
							| (static_cast<unsigned long long>(_mm_movemask_epi8(r3)) << 48);
						return _first + std::countr_zero(mask) / static_cast<int>(sizeof(T));
					}
				}
			}

			// 2단계: 16바이트(블록 1개)씩. 찾으면 위치까지 계산한다.
			for (; _last - _first >= PerBlock; _first += PerBlock)
			{
				// 바이트마다 1비트씩 모은 16비트 마스크
				const unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(CompareBlock(_first, key)));
				if (mask != 0)
					return _first + std::countr_zero(mask) / static_cast<int>(sizeof(T));
			}

			// 3단계: 16바이트가 안 되는 나머지
			return FindScalar(_first, _last, _value);
		}
#endif
	}

	// [_first, _last)에서 _value와 같은 첫 원소의 주소. 없으면 _last
	template<typename T>
	[[nodiscard]] const T* Find(const T* _first, const T* _last, const T& _value)
	{
#if DS_HAS_SSE2
		if constexpr (Detail::IsBitwiseComparable<T>)
			return Detail::FindSse2(_first, _last, _value);
		else
#endif
			return Detail::FindScalar(_first, _last, _value);
	}

	// _predicate(원소)가 true인 첫 원소의 주소. 없으면 _last
	template<typename T, typename Predicate>
	[[nodiscard]] constexpr T* FindIf(T* _first, T* _last, Predicate _predicate)
	{
		for (; _first != _last; ++_first)
		{
			if (_predicate(*_first))
				break;
		}
		return _first;
	}

	// 하나라도 _predicate가 true면 true. 빈 구간은 false. "하나도 없다"는 !AnyOf(...)로 쓴다
	template<typename T, typename Predicate>
	[[nodiscard]] constexpr bool AnyOf(T* _first, T* _last, Predicate _predicate)
	{
		return DreamSTL::FindIf(_first, _last, DreamSTL::Move(_predicate)) != _last;
	}

	// 모두 _predicate가 true면 true. 어긋나는 원소가 없다는 뜻이므로 빈 구간도 true
	template<typename T, typename Predicate>
	[[nodiscard]] constexpr bool AllOf(T* _first, T* _last, Predicate _predicate)
	{
		return DreamSTL::FindIf(_first, _last, [&](T& _element) { return !_predicate(_element); }) == _last;
	}

	// _value와 같은 원소의 개수
	template<typename T>
	[[nodiscard]] constexpr std::size_t Count(const T* _first, const T* _last, const T& _value)
	{
		std::size_t count = 0;
		for (; _first != _last; ++_first)
		{
			if (*_first == _value)
				++count;
		}
		return count;
	}

	// 가장 작은 원소의 주소. 여럿이면 그중 첫 번째, 빈 구간이면 _last.
	// _compare(a, b)는 Sort처럼 a가 b보다 작을 때만 true
	template<typename T, typename Compare = std::less<>>
	[[nodiscard]] constexpr T* MinElement(T* _first, T* _last, Compare _compare = {})
	{
		T* smallest = _first;
		for (T* element = _first; element != _last; ++element)
		{
			if (_compare(*element, *smallest))
				smallest = element;
		}
		return smallest;
	}

	// 가장 큰 원소의 주소. 여럿이면 그중 첫 번째, 빈 구간이면 _last
	template<typename T, typename Compare = std::less<>>
	[[nodiscard]] constexpr T* MaxElement(T* _first, T* _last, Compare _compare = {})
	{
		T* largest = _first;
		for (T* element = _first; element != _last; ++element)
		{
			if (_compare(*largest, *element))
				largest = element;
		}
		return largest;
	}

	// [_first, _last)와 _otherFirst부터 같은 개수의 원소가 모두 같은지 비교한다.
	// 두 구간의 길이가 같은지는 부르는 쪽에서 먼저 확인해야 한다.
	template<typename T>
	[[nodiscard]] bool Equal(const T* _first, const T* _last, const T* _otherFirst)
	{
		if constexpr (Detail::IsBitwiseComparable<T>)
		{
			const std::size_t count = static_cast<std::size_t>(_last - _first);
			return count == 0 || std::memcmp(_first, _otherFirst, sizeof(T) * count) == 0;
		}
		else
		{
			for (; _first != _last; ++_first, ++_otherFirst)
			{
				if (!(*_first == *_otherFirst))
					return false;
			}
			return true;
		}
	}

	// [_first, _last)를 _destLast에서 끝나는 자리로 이동 대입한다. 뒤에서부터 옮기므로
	// 목적지가 원본보다 뒤쪽이면 겹쳐도 안전하다. 옮긴 구간의 시작 주소를 반환한다.
	// 주의: 목적지에는 이미 살아 있는 객체가 있어야 한다(생성이 아니라 대입).
	template<typename T>
	T* MoveBackward(T* _first, T* _last, T* _destLast)
	{
		if constexpr (std::is_trivially_copyable_v<T>)
		{
			const std::size_t count = static_cast<std::size_t>(_last - _first);
			T* destFirst = _destLast - count;

			if (count != 0)
				std::memmove(static_cast<void*>(destFirst), _first, sizeof(T) * count);

			return destFirst;
		}
		else
		{
			while (_first != _last)
			{
				--_last;
				--_destLast;
				*_destLast = DreamSTL::Move(*_last);
			}
			return _destLast;
		}
	}

	// [_first, _last)를 _destFirst에서 시작하는 자리로 이동 대입한다. 앞에서부터 옮기므로
	// 목적지가 원본보다 앞쪽이면 겹쳐도 안전하다. 옮긴 구간의 끝 주소를 반환한다.
	// 주의: 목적지에는 이미 살아 있는 객체가 있어야 한다(생성이 아니라 대입).
	template<typename T>
	T* MoveForward(T* _first, T* _last, T* _destFirst)
	{
		if constexpr (std::is_trivially_copyable_v<T>)
		{
			const std::size_t count = static_cast<std::size_t>(_last - _first);

			if (count != 0)
				std::memmove(static_cast<void*>(_destFirst), _first, sizeof(T) * count);

			return _destFirst + count;
		}
		else
		{
			while (_first != _last)
			{
				*_destFirst = DreamSTL::Move(*_first);
				++_first;
				++_destFirst;
			}
			return _destFirst;
		}
	}

	// 아래 두 함수는 [_first, _last)의 "빈 메모리"에 객체를 생성한다.
	// 이미 살아 있는 객체가 있는 곳에 쓰면 기존 객체의 소멸자가 불리지 않는다.

	// 모든 칸을 _value의 복사본으로 생성
	template<typename T>
	void ConstructFill(T* _first, T* _last, const T& _value)
	{
		for (; _first != _last; ++_first)
		{
			new (_first) T(_value);
		}
	}

	// 모든 칸을 T()로 생성. int, 포인터 등은 0이 된다
	template<typename T>
	void ConstructDefault(T* _first, T* _last)
	{
		if constexpr (std::is_scalar_v<T>)
		{
			// MSVC는 new T() 루프를 벡터화하지 못하지만, 값을 채우는 루프는 벡터화한다
			ConstructFill(_first, _last, T());
		}
		else
		{
			for (; _first != _last; ++_first)
			{
				new (_first) T();
			}
		}
	}

	// [_first, _last)의 객체를 파괴한다. 메모리는 해제하지 않는다
	template<typename T>
	void DestroyRange(T* _first, T* _last) noexcept
	{
		if constexpr (!std::is_trivially_destructible_v<T>)
		{
			for (; _first != _last; ++_first)
			{
				_first->~T();
			}
		}
	}

	namespace Detail
	{
		inline constexpr std::ptrdiff_t InsertionSortThreshold = 16;

		// 삽입 정렬: 앞쪽은 항상 정렬된 상태로 두고, 다음 원소를 알맞은 자리에 끼워 넣는다.
		// O(n^2)이지만 원소가 적으면 가장 빠르다.
		template<typename T, typename Compare>
		void InsertionSort(T* _first, T* _last, Compare& _compare)
		{
			if (_first == _last)
				return;

			for (T* cur = _first + 1; cur != _last; ++cur)
			{
				if (!_compare(*cur, *(cur - 1)))
					continue;   // 이미 제자리

				T value(DreamSTL::Move(*cur));
				T* hole = cur;
				do
				{
					*hole = DreamSTL::Move(*(hole - 1));
					--hole;
				} while (hole != _first && _compare(value, *(hole - 1)));

				*hole = DreamSTL::Move(value);
			}
		}

		// _root의 원소를 자식보다 작지 않은 자리까지 아래로 내린다 (최대 힙)
		template<typename T, typename Compare>
		void SiftDown(T* _first, std::ptrdiff_t _root, std::ptrdiff_t _count, Compare& _compare)
		{
			T value(DreamSTL::Move(_first[_root]));
			for (;;)
			{
				std::ptrdiff_t child = _root * 2 + 1;
				if (child >= _count)
					break;
				if (child + 1 < _count && _compare(_first[child], _first[child + 1]))
					++child;   // 두 자식 중 큰 쪽
				if (!_compare(value, _first[child]))
					break;

				_first[_root] = DreamSTL::Move(_first[child]);
				_root = child;
			}
			_first[_root] = DreamSTL::Move(value);
		}

		// 힙 정렬: 퀵소트보다 느리지만 어떤 입력이든 O(n log n)이 보장된다.
		template<typename T, typename Compare>
		void HeapSort(T* _first, T* _last, Compare& _compare)
		{
			const std::ptrdiff_t count = _last - _first;

			for (std::ptrdiff_t root = count / 2 - 1; root >= 0; --root)
				SiftDown(_first, root, count, _compare);

			for (std::ptrdiff_t end = count - 1; end > 0; --end)
			{
				DreamSTL::Swap(_first[0], _first[end]);   // 가장 큰 원소를 맨 뒤로
				SiftDown(_first, 0, end, _compare);
			}
		}

		// 세 원소를 제자리에서 정렬한다: *_a <= *_b <= *_c
		template<typename T, typename Compare>
		void SortThree(T* _a, T* _b, T* _c, Compare& _compare)
		{
			if (_compare(*_b, *_a)) DreamSTL::Swap(*_a, *_b);
			if (_compare(*_c, *_b))
			{
				DreamSTL::Swap(*_b, *_c);
				if (_compare(*_b, *_a)) DreamSTL::Swap(*_a, *_b);
			}
		}

		// 처음, 가운데, 마지막 원소의 중간값을 기준으로 구간을 나누고, 기준값의 최종 위치를 반환한다.
		// 결과: [기준값 이하] 기준값 [기준값 이상]. 원소가 3개 이상이어야 한다.
		template<typename T, typename Compare>
		[[nodiscard]] T* Partition(T* _first, T* _last, Compare& _compare)
		{
			T* mid = _first + (_last - _first) / 2;
			SortThree(_first, mid, _last - 1, _compare);

			T* pivot = _last - 2;
			DreamSTL::Swap(*mid, *pivot);   // 나누는 동안 기준값을 끝에서 두 번째 자리에 치워 둔다

			// *_first <= 기준값이고 왼쪽 탐색은 기준값 자신을 만나면 멈춘다. 그래서 범위 검사가 필요 없다.
			// 여기서 assert가 나면 비교 함수가 잘못된 것이다 (예: < 대신 <= 사용).
			T* left = _first;
			T* right = pivot;
			for (;;)
			{
				do { ++left; DS_ASSERT(left <= pivot); } while (_compare(*left, *pivot));
				do { --right; DS_ASSERT(right >= _first); } while (_compare(*pivot, *right));

				if (left >= right)
					break;
				DreamSTL::Swap(*left, *right);
			}
			if (left != pivot)
				DreamSTL::Swap(*left, *pivot);
			return left;
		}

		template<typename T, typename Compare>
		void IntroSort(T* _first, T* _last, int _depthLimit, Compare& _compare)
		{
			while (_last - _first > InsertionSortThreshold)
			{
				if (_depthLimit == 0)
				{
					HeapSort(_first, _last, _compare);   // 계속 한쪽으로 치우쳐 나뉘고 있다
					return;
				}
				--_depthLimit;

				T* pivot = Partition(_first, _last, _compare);

				// 작은 쪽만 재귀하고 큰 쪽은 반복문으로 처리한다
				if (pivot - _first < _last - (pivot + 1))
				{
					IntroSort(_first, pivot, _depthLimit, _compare);
					_first = pivot + 1;
				}
				else
				{
					IntroSort(pivot + 1, _last, _depthLimit, _compare);
					_last = pivot;
				}
			}
			InsertionSort(_first, _last, _compare);
		}
	}

	// [_first, _last)를 정렬한다. 기본은 오름차순이며, _compare(a, b)는 a가 b보다 앞에 와야 할 때만 true.
	// 같은 값끼리의 원래 순서는 유지되지 않는다(불안정 정렬).
	template<typename T, typename Compare = std::less<>>
	void Sort(T* _first, T* _last, Compare _compare = {})
	{
		const std::size_t count = static_cast<std::size_t>(_last - _first);
		const int depthLimit = 2 * static_cast<int>(std::bit_width(count));
		Detail::IntroSort(_first, _last, depthLimit, _compare);
	}
}
