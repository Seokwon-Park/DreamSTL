#pragma once
#include <cassert>

#ifndef DTL_ASSERT
	#define DTL_ASSERT(expr) assert(expr)
#endif

// Core.h
#if defined(_MSC_VER)
#define DTL_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define DTL_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

// 컴파일러가 inline하지 않기로 해도 강제한다. 코드가 커지므로 재 보고 효과가 있는 작은 함수에만 쓸 것
#if defined(_MSC_VER)
#define DTL_FORCE_INLINE __forceinline
#else
#define DTL_FORCE_INLINE inline __attribute__((always_inline))
#endif

// Move, Forward처럼 캐스팅만 하는 함수에 붙인다. 최적화를 끈 Debug에서도 함수를 호출하지 않는다.
// MSVC는 본문이 return static_cast 한 줄인 함수에만 허용한다.
#if defined(_MSC_VER) && !defined(__clang__)
#define DTL_CAST_FUNCTION [[msvc::intrinsic]]
#else
#define DTL_CAST_FUNCTION [[gnu::always_inline]]
#endif
