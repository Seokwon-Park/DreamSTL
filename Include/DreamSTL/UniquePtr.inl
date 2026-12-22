#pragma once

#include "UniquePtr.h"

namespace DreamSTL
{
	// ---------------------------------------------------------------- 기본 삭제자

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline DefaultDelete<T>::DefaultDelete(const DefaultDelete<U>&) noexcept
	{
		static_assert(std::is_same_v<std::remove_cv_t<U>, std::remove_cv_t<T>> || std::has_virtual_destructor_v<T>,
			"부모 타입에 가상 소멸자가 없으면 자식의 소멸자가 불리지 않는다");
	}

	template<typename T>
	inline void DefaultDelete<T>::operator()(T* _ptr) const noexcept
	{
		static_assert(sizeof(T) > 0, "전방 선언만 된 타입은 삭제할 수 없다. 소유한 클래스의 소멸자를 .cpp에서 정의할 것");
		if constexpr (requires { T::DeferredDestroy(_ptr); })
		{
			T::DeferredDestroy(_ptr);
		}
		else
		{
			delete _ptr;
		}
	}

	// ---------------------------------------------------------------- 생성 / 소멸

	template<typename T, typename Deleter>
	inline UniquePtr<T, Deleter>::UniquePtr(Pointer _ptr) noexcept requires CanDefaultDeleter
		: ptr(_ptr)
	{
	}

	template<typename T, typename Deleter>
	inline UniquePtr<T, Deleter>::UniquePtr(Pointer _ptr, Deleter _deleter) noexcept
		: ptr(_ptr), deleter(std::move(_deleter))
	{
	}

	template<typename T, typename Deleter>
	inline UniquePtr<T, Deleter>::UniquePtr(UniquePtr&& _other) noexcept
		: ptr(_other.Release()), deleter(std::move(_other.deleter))
	{
	}

	template<typename T, typename Deleter>
	template<typename U, typename E>
		requires (std::is_convertible_v<U*, T*> && std::is_convertible_v<E, Deleter>)
	inline UniquePtr<T, Deleter>::UniquePtr(UniquePtr<U, E>&& _other) noexcept
		: ptr(_other.Release()), deleter(std::move(_other.GetDeleter()))
	{
	}

	template<typename T, typename Deleter>
	inline UniquePtr<T, Deleter>::~UniquePtr()
	{
		Reset();
	}

	template<typename T, typename Deleter>
	inline UniquePtr<T, Deleter>& UniquePtr<T, Deleter>::operator=(UniquePtr&& _other) noexcept
	{
		// _other를 먼저 비우므로 자기 자신을 대입해도 안전하다.
		// 기존 객체는 기존 삭제자로 지워야 하므로 삭제자는 나중에 바꾼다.
		Reset(_other.Release());
		deleter = std::move(_other.deleter);
		return *this;
	}

	template<typename T, typename Deleter>
	inline UniquePtr<T, Deleter>& UniquePtr<T, Deleter>::operator=(std::nullptr_t) noexcept
	{
		Reset();
		return *this;
	}

	template<typename T, typename Deleter>
	template<typename U, typename E>
		requires (std::is_convertible_v<U*, T*> && std::is_assignable_v<Deleter&, E&&>)
	inline UniquePtr<T, Deleter>& UniquePtr<T, Deleter>::operator=(UniquePtr<U, E>&& _other) noexcept
	{
		Reset(_other.Release());
		deleter = std::move(_other.GetDeleter());
		return *this;
	}

	// ---------------------------------------------------------------- 접근

	template<typename T, typename Deleter>
	inline std::add_lvalue_reference_t<T> UniquePtr<T, Deleter>::operator*() const noexcept
	{
		DS_ASSERT(IsValid());
		return *ptr;
	}

	template<typename T, typename Deleter>
	inline typename UniquePtr<T, Deleter>::Pointer UniquePtr<T, Deleter>::operator->() const noexcept
	{
		DS_ASSERT(IsValid());
		return ptr;
	}

	// ---------------------------------------------------------------- 소유권 조작

	template<typename T, typename Deleter>
	inline typename UniquePtr<T, Deleter>::Pointer UniquePtr<T, Deleter>::Release() noexcept
	{
		Pointer old = ptr;
		ptr = nullptr;
		return old;
	}

	template<typename T, typename Deleter>
	inline void UniquePtr<T, Deleter>::Reset(Pointer _ptr) noexcept
	{
		// 먼저 교체하고 나서 삭제한다. 삭제되는 객체의 소멸자가 이 UniquePtr를 다시 건드려도
		// 이미 삭제 중인 객체를 보거나 두 번 삭제하지 않는다.
		Pointer old = ptr;
		ptr = _ptr;
		if (old != nullptr)
		{
			deleter(old);
		}
	}

	template<typename T, typename Deleter>
	inline void UniquePtr<T, Deleter>::Swap(UniquePtr& _other) noexcept
	{
		using std::swap;
		swap(ptr, _other.ptr);
		swap(deleter, _other.deleter);
	}

	template<typename T, typename Deleter>
	template<typename U>
		requires std::is_convertible_v<T*, U*>
	inline UniquePtr<T, Deleter>::operator std::shared_ptr<U>() &&
	{
		if (!IsValid()) return nullptr;
		return std::shared_ptr<U>(Release(), std::move(deleter));   // 할당에 실패하면 shared_ptr가 객체를 삭제한다
	}

	// ---------------------------------------------------------------- 생성 헬퍼 / 비교

	template<typename T, typename... Args>
	inline UniquePtr<T> MakeUnique(Args&&... _args)
	{
		return UniquePtr<T>(new T(std::forward<Args>(_args)...));
	}

	template<typename T1, typename D1, typename T2, typename D2>
	inline bool operator==(const UniquePtr<T1, D1>& _lhs, const UniquePtr<T2, D2>& _rhs) noexcept
	{
		return _lhs.Get() == _rhs.Get();
	}

	template<typename T, typename D>
	inline bool operator==(const UniquePtr<T, D>& _lhs, std::nullptr_t) noexcept
	{
		return !_lhs.IsValid();
	}
}
