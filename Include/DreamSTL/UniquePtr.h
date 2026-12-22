#pragma once
#include <cstddef>
#include <memory>        // std::shared_ptr로 넘기는 변환
#include <type_traits>
#include <utility>

#include "Core.h"

namespace DreamSTL
{
	// ---------------------------------------------------------------- 기본 삭제자

	// 보통은 바로 delete한다. 타입에 static void DeferredDestroy(T*)가 있으면 (부모에게 물려받은 것도 포함)
	// 삭제를 거기에 맡긴다. GPU가 다 쓸 때까지 기다려야 하는 리소스 같은 타입을 위한 것이다.
	template<typename T>
	struct DefaultDelete
	{
		constexpr DefaultDelete() noexcept = default;

		// DefaultDelete<Derived> -> DefaultDelete<Base> 변환 허용
		template<typename U>
			requires std::is_convertible_v<U*, T*>
		DefaultDelete(const DefaultDelete<U>&) noexcept;

		void operator()(T* _ptr) const noexcept;
	};

	// ---------------------------------------------------------------- UniquePtr

	// 객체 하나를 혼자 소유하는 포인터. 사라질 때 객체를 삭제한다. 복사는 안 되고 이동만 된다.
	template<typename T, typename Deleter = DefaultDelete<T>>
	class UniquePtr
	{
		static_assert(!std::is_array_v<T>, "배열은 지원하지 않는다. DreamSTL::Array를 사용할 것");

		// 함수 포인터 삭제자는 기본값이 nullptr이라 삭제할 때 죽는다. 반드시 직접 넘기게 한다
		static constexpr bool CanDefaultDeleter = std::is_default_constructible_v<Deleter> && !std::is_pointer_v<Deleter>;

	public:
		using ElementType = T;
		using DeleterType = Deleter;
		using Pointer = T*;

	public:
		// 생성 / 소멸
		constexpr UniquePtr() noexcept requires CanDefaultDeleter {}
		constexpr UniquePtr(std::nullptr_t) noexcept requires CanDefaultDeleter {}
		explicit UniquePtr(Pointer _ptr) noexcept requires CanDefaultDeleter;
		UniquePtr(Pointer _ptr, Deleter _deleter) noexcept;

		UniquePtr(const UniquePtr&) = delete;               // 복사 금지 (단독 소유)
		UniquePtr(UniquePtr&& _other) noexcept;             // 소유권 이전, _other는 nullptr

		// UniquePtr<Derived> -> UniquePtr<Base> 이동 허용
		template<typename U, typename E>
			requires (std::is_convertible_v<U*, T*> && std::is_convertible_v<E, Deleter>)
		UniquePtr(UniquePtr<U, E>&& _other) noexcept;

		~UniquePtr();

		UniquePtr& operator=(const UniquePtr&) = delete;
		UniquePtr& operator=(UniquePtr&& _other) noexcept;
		UniquePtr& operator=(std::nullptr_t) noexcept;      // Reset()

		template<typename U, typename E>
			requires (std::is_convertible_v<U*, T*> && std::is_assignable_v<Deleter&, E&&>)
		UniquePtr& operator=(UniquePtr<U, E>&& _other) noexcept;

		// 접근
		[[nodiscard]] std::add_lvalue_reference_t<T> operator*() const noexcept;    // DS_ASSERT(IsValid())
		[[nodiscard]] Pointer operator->() const noexcept;                          // DS_ASSERT(IsValid())
		[[nodiscard]] Pointer Get() const noexcept { return ptr; }

		[[nodiscard]] bool IsValid() const noexcept { return ptr != nullptr; }
		explicit operator bool() const noexcept { return ptr != nullptr; }

		[[nodiscard]] Deleter&       GetDeleter() noexcept { return deleter; }
		[[nodiscard]] const Deleter& GetDeleter() const noexcept { return deleter; }

		// 소유권 조작
		[[nodiscard]] Pointer Release() noexcept;           // 소유권 포기, 포인터 반환 (삭제 안 함)
		void Reset(Pointer _ptr = nullptr) noexcept;        // 기존 객체 삭제 후 _ptr 소유
		void Swap(UniquePtr& _other) noexcept;

		// std::shared_ptr로 소유권을 넘긴다. 삭제자도 같이 넘어간다
		template<typename U>
			requires std::is_convertible_v<T*, U*>
		operator std::shared_ptr<U>() &&;

	private:
		Pointer ptr = nullptr;
		DS_NO_UNIQUE_ADDRESS Deleter deleter{};
	};

	// ---------------------------------------------------------------- 생성 헬퍼 / 비교

	template<typename T, typename... Args>
	[[nodiscard]] UniquePtr<T> MakeUnique(Args&&... _args);

	template<typename T1, typename D1, typename T2, typename D2>
	[[nodiscard]] bool operator==(const UniquePtr<T1, D1>& _lhs, const UniquePtr<T2, D2>& _rhs) noexcept;

	template<typename T, typename D>
	[[nodiscard]] bool operator==(const UniquePtr<T, D>& _lhs, std::nullptr_t) noexcept;

	static_assert(sizeof(UniquePtr<int>) == sizeof(int*));   // 삭제자가 공간을 차지하지 않는지 확인
}

#include "UniquePtr.inl"
