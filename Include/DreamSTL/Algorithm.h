#pragma once
#include <bit>
#include <cstddef>
#include <cstring>
#include <new>
#include <type_traits>
#include <utility>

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

			// 1단계: 64바이트(블록 4개)씩. 이 안에 있는지 없는지만 확인한다.
			for (; _last - _first >= PerBlock * 4; _first += PerBlock * 4)
			{
				const __m128i r0 = CompareBlock(_first, key);
				const __m128i r1 = CompareBlock(_first + PerBlock, key);
				const __m128i r2 = CompareBlock(_first + PerBlock * 2, key);
				const __m128i r3 = CompareBlock(_first + PerBlock * 3, key);

				const __m128i any = _mm_or_si128(_mm_or_si128(r0, r1), _mm_or_si128(r2, r3));
				if (_mm_movemask_epi8(any) != 0)
					break;   // 이 64바이트 안에 있다. 정확한 위치는 2단계가 찾는다.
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
				std::memmove(destFirst, _first, sizeof(T) * count);

			return destFirst;
		}
		else
		{
			while (_first != _last)
			{
				--_last;
				--_destLast;
				*_destLast = std::move(*_last);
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
				std::memmove(_destFirst, _first, sizeof(T) * count);

			return _destFirst + count;
		}
		else
		{
			while (_first != _last)
			{
				*_destFirst = std::move(*_first);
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
}
