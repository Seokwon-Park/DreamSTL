#pragma once

#include "SharedPtr.h"

#include <memory>        // std::addressof

namespace DreamSTL
{
	// ---------------------------------------------------------------- 제어 블록

	inline void SharedControlBlock::AddStrong() noexcept
	{
		// relaxed: 부르는 쪽이 이미 참조를 갖고 있어 객체가 살아 있는 것이 확실하다.
		// 숫자만 정확하면 되고, 이 증가로 다른 메모리의 순서를 맞출 필요가 없다.
		[[maybe_unused]] const CountType old = strong.fetch_add(1, std::memory_order_relaxed);
		DS_ASSERT(old != 0);     // 이미 죽은 객체를 되살리려 함
	}

	inline bool SharedControlBlock::TryAddStrong() noexcept
	{
		// "0인지 확인"과 "증가"가 나뉘면 그 사이에 마지막 SharedPtr가 객체를 지울 수 있다.
		// 확인한 값 그대로일 때만 증가하도록 CAS를 쓴다. 한 번 0이 된 카운트는 다시 올라가지 않는다.
		//
		// relaxed: 성공했다면 강한 참조가 아직 있었다는 뜻이라 AddStrong과 같은 상황이다.
		// 객체의 생성이 보이는 것은 이 WeakPtr를 다른 스레드에 넘길 때의 동기화가 보장한다.
		CountType count = strong.load(std::memory_order_relaxed);
		while (count != 0)
		{
			if (strong.compare_exchange_weak(count, count + 1, std::memory_order_relaxed, std::memory_order_relaxed))
			{
				return true;
			}
		}
		return false;
	}

	inline void SharedControlBlock::ReleaseStrong() noexcept
	{
		// release: 내가 객체에 쓴 내용이, 객체를 소멸시킬 스레드에게 감소보다 먼저 보이게 한다.
		// acquire: 내가 마지막이면 다른 스레드들이 쓴 내용을 모두 본 다음에 소멸시킨다.
		const CountType old = strong.fetch_sub(1, std::memory_order_acq_rel);
		DS_ASSERT(old != 0);
		if (old == 1)
		{
			DestroyObject();
			ReleaseWeak();       // 강한 참조 전체가 함께 들고 있던 약한 참조 1개
		}
	}

	inline void SharedControlBlock::AddWeak() noexcept
	{
		// relaxed: AddStrong과 같은 이유. 부르는 쪽의 참조가 블록을 살려 두고 있다
		[[maybe_unused]] const CountType old = weak.fetch_add(1, std::memory_order_relaxed);
		DS_ASSERT(old != 0);
	}

	inline void SharedControlBlock::ReleaseWeak() noexcept
	{
		// 1이면 남은 참조가 내 것뿐이라 다른 스레드가 이 값을 바꿀 수 없다. 비싼 원자적 감소를 건너뛴다.
		// WeakPtr를 쓰지 않는 대부분의 객체가 이 길로 간다.
		// acquire / acq_rel: ReleaseStrong과 같은 이유. 다른 스레드가 블록을 다 쓴 다음에 해제해야 한다.
		if (weak.load(std::memory_order_acquire) == 1 || weak.fetch_sub(1, std::memory_order_acq_rel) == 1)
		{
			DestroySelf();
		}
	}

	template<typename T, typename Deleter>
	inline SharedPointerBlock<T, Deleter>::SharedPointerBlock(T* _ptr, Deleter&& _deleter) noexcept
		: ptr(_ptr), deleter(DreamSTL::Move(_deleter))
	{
	}

	template<typename T, typename Deleter>
	inline void SharedPointerBlock<T, Deleter>::DestroyObject() noexcept
	{
		deleter(ptr);
	}

	template<typename T, typename Deleter>
	inline void SharedPointerBlock<T, Deleter>::DestroySelf() noexcept
	{
		delete this;
	}

	template<typename T>
	template<typename... Args>
	inline SharedObjectBlock<T>::SharedObjectBlock(Args&&... _args)
		: object(DreamSTL::Forward<Args>(_args)...)
	{
	}

	template<typename T>
	inline T* SharedObjectBlock<T>::Object() noexcept
	{
		return std::addressof(object);
	}

	template<typename T>
	inline void SharedObjectBlock<T>::DestroyObject() noexcept
	{
		// DefaultDelete를 거치지 않는다. 이 주소는 new가 돌려준 주소가 아니라서 DeferredDestroy가 delete하면 깨진다
		object.~T();
	}

	template<typename T>
	inline void SharedObjectBlock<T>::DestroySelf() noexcept
	{
		delete this;
	}

	// ---------------------------------------------------------------- SharedPtr 생성 / 소멸

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline SharedPtr<T>::SharedPtr(U* _ptr)
		: SharedPtr(UniquePtr<U>(_ptr))      // 제어 블록 할당이 실패하면 UniquePtr가 객체를 지운다
	{
	}

	template<typename T>
	template<typename U, typename Deleter>
		requires (std::is_convertible_v<U*, T*> && std::is_invocable_v<Deleter&, U*>)
	inline SharedPtr<T>::SharedPtr(U* _ptr, Deleter _deleter)
		: SharedPtr(UniquePtr<U, Deleter>(_ptr, DreamSTL::Move(_deleter)))
	{
	}

	template<typename T>
	template<typename U, typename Deleter>
		requires std::is_convertible_v<U*, T*>
	inline SharedPtr<T>::SharedPtr(UniquePtr<U, Deleter>&& _other)
	{
		if (!_other.IsValid()) return;

		// 할당이 끝난 다음에 소유권을 가져온다. 먼저 가져오면 할당이 실패했을 때 객체가 샌다
		control = new SharedPointerBlock<U, Deleter>(_other.Get(), DreamSTL::Move(_other.GetDeleter()));
		ptr = _other.Release();
	}

	template<typename T>
	inline SharedPtr<T>::SharedPtr(const SharedPtr& _other) noexcept
		: ptr(_other.ptr), control(_other.control)
	{
		if (control != nullptr) control->AddStrong();
	}

	template<typename T>
	inline SharedPtr<T>::SharedPtr(SharedPtr&& _other) noexcept
		: ptr(_other.ptr), control(_other.control)
	{
		_other.ptr = nullptr;
		_other.control = nullptr;
	}

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline SharedPtr<T>::SharedPtr(const SharedPtr<U>& _other) noexcept
		: SharedPtr(_other, _other.ptr)
	{
	}

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline SharedPtr<T>::SharedPtr(SharedPtr<U>&& _other) noexcept
		: SharedPtr(DreamSTL::Move(_other), _other.ptr)
	{
	}

	template<typename T>
	template<typename U>
	inline SharedPtr<T>::SharedPtr(const SharedPtr<U>& _owner, Pointer _ptr) noexcept
		: ptr(_ptr), control(_owner.control)
	{
		if (control != nullptr) control->AddStrong();
	}

	template<typename T>
	template<typename U>
	inline SharedPtr<T>::SharedPtr(SharedPtr<U>&& _owner, Pointer _ptr) noexcept
		: ptr(_ptr), control(_owner.control)
	{
		_owner.ptr = nullptr;
		_owner.control = nullptr;
	}

	template<typename T>
	inline SharedPtr<T>::~SharedPtr()
	{
		Reset();
	}

	// 대입은 모두 "새 값을 임시 객체로 만들고 교체"한다. 자기 대입에 안전하고,
	// 옛 객체가 _other를 들고 있던 경우(node = node->next)에도 _other를 다 읽은 뒤에 옛 객체가 사라진다.

	template<typename T>
	inline SharedPtr<T>& SharedPtr<T>::operator=(const SharedPtr& _other) noexcept
	{
		SharedPtr(_other).Swap(*this);
		return *this;
	}

	template<typename T>
	inline SharedPtr<T>& SharedPtr<T>::operator=(SharedPtr&& _other) noexcept
	{
		SharedPtr(DreamSTL::Move(_other)).Swap(*this);
		return *this;
	}

	template<typename T>
	inline SharedPtr<T>& SharedPtr<T>::operator=(std::nullptr_t) noexcept
	{
		Reset();
		return *this;
	}

	template<typename T>
	inline SharedPtr<T> SharedPtr<T>::Adopt(Pointer _ptr, SharedControlBlock* _control) noexcept
	{
		SharedPtr result;
		result.ptr = _ptr;
		result.control = _control;
		return result;
	}

	// ---------------------------------------------------------------- SharedPtr 접근

	template<typename T>
	inline std::add_lvalue_reference_t<T> SharedPtr<T>::operator*() const noexcept
	{
		DS_ASSERT(IsValid());
		return *ptr;
	}

	template<typename T>
	inline typename SharedPtr<T>::Pointer SharedPtr<T>::operator->() const noexcept
	{
		DS_ASSERT(IsValid());
		return ptr;
	}

	template<typename T>
	inline typename SharedPtr<T>::CountType SharedPtr<T>::UseCount() const noexcept
	{
		return control != nullptr ? control->StrongCount() : 0;
	}

	// ---------------------------------------------------------------- SharedPtr 소유권 조작

	template<typename T>
	inline void SharedPtr<T>::Reset() noexcept
	{
		// 먼저 비우고 나서 놓는다. 삭제되는 객체의 소멸자가 이 SharedPtr를 다시 건드려도
		// 이미 삭제 중인 객체를 보거나 카운트를 두 번 내리지 않는다.
		SharedControlBlock* old = control;
		ptr = nullptr;
		control = nullptr;
		if (old != nullptr) old->ReleaseStrong();
	}

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline void SharedPtr<T>::Reset(U* _ptr)
	{
		SharedPtr(_ptr).Swap(*this);
	}

	template<typename T>
	template<typename U, typename Deleter>
		requires (std::is_convertible_v<U*, T*> && std::is_invocable_v<Deleter&, U*>)
	inline void SharedPtr<T>::Reset(U* _ptr, Deleter _deleter)
	{
		SharedPtr(_ptr, DreamSTL::Move(_deleter)).Swap(*this);
	}

	template<typename T>
	inline void SharedPtr<T>::Swap(SharedPtr& _other) noexcept
	{
		DreamSTL::Swap(ptr, _other.ptr);
		DreamSTL::Swap(control, _other.control);
	}

	// ---------------------------------------------------------------- WeakPtr 생성 / 소멸

	template<typename T>
	template<typename U>
	inline typename WeakPtr<T>::Pointer WeakPtr<T>::ConvertPointer(const WeakPtr<U>& _other) noexcept
	{
		// 가상 상속한 부모로 바꾸려면 객체 안의 vtable을 읽어야 하는데, 객체가 이미 죽었을 수 있다.
		// 그때만 Lock으로 살려 두고 바꾼다. 가상 상속인지는 부모 -> 자식 static_cast가 되는지로 알 수 있다.
		if constexpr (requires { static_cast<const volatile U*>(static_cast<const volatile T*>(nullptr)); })
		{
			return _other.ptr;
		}
		else
		{
			const SharedPtr<T> locked = _other.Lock();
			return locked.Get();
		}
	}

	template<typename T>
	inline WeakPtr<T>::WeakPtr(const WeakPtr& _other) noexcept
		: ptr(_other.ptr), control(_other.control)
	{
		if (control != nullptr) control->AddWeak();
	}

	template<typename T>
	inline WeakPtr<T>::WeakPtr(WeakPtr&& _other) noexcept
		: ptr(_other.ptr), control(_other.control)
	{
		_other.ptr = nullptr;
		_other.control = nullptr;
	}

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline WeakPtr<T>::WeakPtr(const SharedPtr<U>& _shared) noexcept
		: ptr(_shared.ptr), control(_shared.control)
	{
		if (control != nullptr) control->AddWeak();
	}

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline WeakPtr<T>::WeakPtr(const WeakPtr<U>& _other) noexcept
		: ptr(ConvertPointer(_other)), control(_other.control)
	{
		if (control != nullptr) control->AddWeak();
	}

	template<typename T>
	template<typename U>
		requires std::is_convertible_v<U*, T*>
	inline WeakPtr<T>::WeakPtr(WeakPtr<U>&& _other) noexcept
		: ptr(ConvertPointer(_other)), control(_other.control)
	{
		_other.ptr = nullptr;
		_other.control = nullptr;
	}

	template<typename T>
	inline WeakPtr<T>::~WeakPtr()
	{
		if (control != nullptr) control->ReleaseWeak();
	}

	template<typename T>
	inline WeakPtr<T>& WeakPtr<T>::operator=(const WeakPtr& _other) noexcept
	{
		WeakPtr(_other).Swap(*this);
		return *this;
	}

	template<typename T>
	inline WeakPtr<T>& WeakPtr<T>::operator=(WeakPtr&& _other) noexcept
	{
		WeakPtr(DreamSTL::Move(_other)).Swap(*this);
		return *this;
	}

	// ---------------------------------------------------------------- WeakPtr 조작

	template<typename T>
	inline SharedPtr<T> WeakPtr<T>::Lock() const noexcept
	{
		if (control == nullptr || !control->TryAddStrong()) return nullptr;
		return SharedPtr<T>::Adopt(ptr, control);
	}

	template<typename T>
	inline bool WeakPtr<T>::IsExpired() const noexcept
	{
		return control == nullptr || control->StrongCount() == 0;
	}

	template<typename T>
	inline void WeakPtr<T>::Reset() noexcept
	{
		WeakPtr().Swap(*this);
	}

	template<typename T>
	inline void WeakPtr<T>::Swap(WeakPtr& _other) noexcept
	{
		DreamSTL::Swap(ptr, _other.ptr);
		DreamSTL::Swap(control, _other.control);
	}

	// ---------------------------------------------------------------- 생성 헬퍼 / 비교

	template<typename T, typename... Args>
	inline SharedPtr<T> MakeShared(Args&&... _args)
	{
		static_assert(!std::is_array_v<T>, "배열은 지원하지 않는다. DreamSTL::Array를 사용할 것");

		// T의 생성자가 예외를 던지면 new가 블록 메모리를 돌려준다
		auto* block = new SharedObjectBlock<std::remove_cv_t<T>>(DreamSTL::Forward<Args>(_args)...);
		return SharedPtr<T>::Adopt(block->Object(), block);
	}

	template<typename T1, typename T2>
	inline bool operator==(const SharedPtr<T1>& _lhs, const SharedPtr<T2>& _rhs) noexcept
	{
		return _lhs.Get() == _rhs.Get();
	}

	template<typename T>
	inline bool operator==(const SharedPtr<T>& _lhs, std::nullptr_t) noexcept
	{
		return !_lhs.IsValid();
	}
}

template<typename T>
inline std::size_t std::hash<DreamSTL::SharedPtr<T>>::operator()(const DreamSTL::SharedPtr<T>& _ptr) const noexcept
{
	return std::hash<T*>{}(_ptr.Get());
}
