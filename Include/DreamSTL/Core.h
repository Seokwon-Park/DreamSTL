#pragma once
#include <cassert>

#ifndef DS_ASSERT
	#define DS_ASSERT(expr) assert(expr)
#endif

// Core.h
#if defined(_MSC_VER)
#define DS_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define DS_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

// 컴파일러가 inline하지 않기로 해도 강제한다. 코드가 커지므로 재 보고 효과가 있는 작은 함수에만 쓸 것
#if defined(_MSC_VER)
#define DS_FORCE_INLINE __forceinline
#else
#define DS_FORCE_INLINE inline __attribute__((always_inline))
#endif
