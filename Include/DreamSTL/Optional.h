#pragma once
#include <new>
#include <type_traits>

#include "Core.h"
#include "Utility.h"

namespace DreamSTL
{
	// 값이 있거나 없다. 할당하지 않고 값을 Optional 안에 둔다.
	// 없는 상태는 {}로 쓴다: return {};  position = {};
	template<typename T>
	class Optional
	{
		static_assert(std::is_object_v<T> && !std::is_array_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T>,
			"Optional에는 참조, 배열, const 타입을 담을 수 없다");

		// 이런 타입은 복사, 이동, 소멸을 컴파일러에 맡긴다(= default). 그래야 Optional도 메모리 복사로 옮길 수 있는 타입이 된다
		static constexpr bool IsTrivial = std::is_trivially_copyable_v<T>;
		static constexpr bool IsNothrowMovable = std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>;

	public:
		using ElementType = T;

		// 생성 / 소멸
		constexpr Optional() noexcept : empty() {}
		constexpr Optional(const T& _value) : value(_value), hasValue(true) {}
		constexpr Optional(T&& _value) noexcept(std::is_nothrow_move_constructible_v<T>) : value(DreamSTL::Move(_value)), hasValue(true) {}

		Optional(const Optional&) requires IsTrivial = default;
		Optional(Optional&&) requires IsTrivial = default;
		Optional& operator=(const Optional&) requires IsTrivial = default;
		Optional& operator=(Optional&&) requires IsTrivial = default;
		~Optional() requires IsTrivial = default;

		Optional(const Optional& _other) requires (!IsTrivial && std::is_copy_constructible_v<T>)
			: empty()
		{
			if (_other.hasValue) Construct(_other.value);
		}

		// 옮긴 뒤에도 _other에는 이동하고 남은 값이 있다
		Optional(Optional&& _other) noexcept(std::is_nothrow_move_constructible_v<T>) requires (!IsTrivial && std::is_move_constructible_v<T>)
			: empty()
		{
			if (_other.hasValue) Construct(DreamSTL::Move(_other.value));
		}

		Optional& operator=(const Optional& _other) requires (!IsTrivial && std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T>)
		{
			if (!_other.hasValue) Reset();
			else if (hasValue) value = _other.value;
			else Construct(_other.value);
			return *this;
		}

		Optional& operator=(Optional&& _other) noexcept(IsNothrowMovable) requires (!IsTrivial && std::is_move_constructible_v<T> && std::is_move_assignable_v<T>)
		{
			if (!_other.hasValue) Reset();
			else if (hasValue) value = DreamSTL::Move(_other.value);
			else Construct(DreamSTL::Move(_other.value));
			return *this;
		}

		~Optional() { Reset(); }

		// 확인
		[[nodiscard]] constexpr bool HasValue() const noexcept { return hasValue; }
		[[nodiscard]] constexpr explicit operator bool() const noexcept { return hasValue; }

		// 접근. 값이 없으면 assert
		[[nodiscard]] constexpr T& operator*() & noexcept { DS_ASSERT(hasValue); return value; }
		[[nodiscard]] constexpr const T& operator*() const& noexcept { DS_ASSERT(hasValue); return value; }
		[[nodiscard]] constexpr T&& operator*() && noexcept { DS_ASSERT(hasValue); return DreamSTL::Move(value); }

		[[nodiscard]] constexpr T* operator->() noexcept { DS_ASSERT(hasValue); return &value; }
		[[nodiscard]] constexpr const T* operator->() const noexcept { DS_ASSERT(hasValue); return &value; }

		// 값이 없으면 _default. 참조가 아니라 새 값을 돌려준다
		[[nodiscard]] constexpr T ValueOr(T _default) const& { return hasValue ? value : DreamSTL::Move(_default); }
		[[nodiscard]] constexpr T ValueOr(T _default) && { return DreamSTL::Move(hasValue ? value : _default); }

		// 변경
		// 있던 값을 지우고 _args로 새로 만든다. 지워질 값을 _args로 넘기면 안 된다
		template<typename... Args>
		T& Emplace(Args&&... _args)
		{
			Reset();
			Construct(DreamSTL::Forward<Args>(_args)...);
			return value;
		}

		void Reset() noexcept
		{
			if (!hasValue) return;
			hasValue = false;
			value.~T();
		}

	private:
		// 비어 있을 때만 부른다. 생성자가 예외를 던지면 빈 채로 남는다
		template<typename... Args>
		void Construct(Args&&... _args)
		{
			::new (static_cast<void*>(&value)) T(DreamSTL::Forward<Args>(_args)...);
			hasValue = true;
		}

	private:
		// T value;로 두면 값이 없을 때도 T가 생성된다. union은 자리만 잡아 두고 생성과 소멸을 우리에게 맡긴다
		union
		{
			char empty;
			T value;
		};
		bool hasValue = false;
	};
}
