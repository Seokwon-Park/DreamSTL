#pragma once
#include <cstring>
#include <new>

#include "Function.h"

namespace DreamSTL
{
	namespace Detail
	{
		// ---------------------------------------------------------------- FunctionBase

		template<typename R, typename... Args>
		inline R FunctionBase<R(Args...)>::operator()(Args... _args) const
		{
			DS_ASSERT(IsValid());

			return operations->invoke(storage, DreamSTL::Forward<Args>(_args)...);
		}

		template<typename R, typename... Args>
		inline void FunctionBase<R(Args...)>::Reset() noexcept
		{
			if (operations == nullptr)
				return;

			// 담긴 것의 소멸자가 이 객체를 다시 볼 수 있으므로 먼저 비운다
			const Operations* const old = operations;
			operations = nullptr;
			if (old->destroy != nullptr)
				old->destroy(storage);
		}

		template<typename R, typename... Args>
		template<typename Target, bool IsCopyable, typename F>
		inline void FunctionBase<R(Args...)>::Construct(F&& _function)
		{
			if (IsEmptyFunction(_function))
				return;

			if constexpr (FitsInline<Target>)
				::new (static_cast<void*>(storage)) Target(DreamSTL::Forward<F>(_function));
			else
				::new (static_cast<void*>(storage)) Target*(new Target(DreamSTL::Forward<F>(_function)));

			operations = &OperationsFor<Target, IsCopyable>;
		}

		template<typename R, typename... Args>
		inline void FunctionBase<R(Args...)>::MoveFrom(FunctionBase& _other) noexcept
		{
			if (_other.operations == nullptr)
				return;

			// 실제 크기를 몰라도 되도록 늘 전체를 복사한다. 크기가 고정이라 함수 호출 없이 몇 명령으로 끝난다
			if (_other.operations->move == nullptr)
				std::memcpy(storage, _other.storage, InlineSize);
			else
				_other.operations->move(storage, _other.storage);

			operations = _other.operations;
			_other.operations = nullptr;
		}

		template<typename R, typename... Args>
		inline void FunctionBase<R(Args...)>::CopyFrom(const FunctionBase& _other)
		{
			if (_other.operations == nullptr)
				return;

			_other.operations->copy(storage, _other.storage);
			operations = _other.operations;   // 복사하다 예외가 나면 빈 상태로 남는다
		}

		template<typename R, typename... Args>
		template<typename Target>
		inline Target* FunctionBase<R(Args...)>::GetTarget(void* _storage) noexcept
		{
			if constexpr (FitsInline<Target>)
				return std::launder(static_cast<Target*>(_storage));
			else
				return *std::launder(static_cast<Target**>(_storage));
		}

		template<typename R, typename... Args>
		template<typename Target, bool IsCopyable>
		constexpr typename FunctionBase<R(Args...)>::Operations FunctionBase<R(Args...)>::MakeOperations() noexcept
		{
			decltype(Operations::invoke) invoke = [](void* _storage, Args&&... _args) -> R
			{
				if constexpr (std::is_void_v<R>)
					static_cast<void>(std::invoke(*GetTarget<Target>(_storage), DreamSTL::Forward<Args>(_args)...));
				else
					return std::invoke(*GetTarget<Target>(_storage), DreamSTL::Forward<Args>(_args)...);
			};

			// 힙에 있으면 주소만 옮기면 되므로 바이트 복사로 충분하다
			decltype(Operations::move) move = nullptr;
			if constexpr (FitsInline<Target> && !(std::is_trivially_move_constructible_v<Target> && std::is_trivially_destructible_v<Target>))
			{
				move = [](void* _dest, void* _source) noexcept
				{
					Target* const source = GetTarget<Target>(_source);
					::new (_dest) Target(DreamSTL::Move(*source));
					source->~Target();
				};
			}

			decltype(Operations::copy) copy = nullptr;
			if constexpr (IsCopyable)
			{
				copy = [](void* _dest, const void* _source)
				{
					const Target& source = *GetTarget<Target>(const_cast<void*>(_source));
					if constexpr (FitsInline<Target>)
						::new (_dest) Target(source);
					else
						::new (_dest) Target*(new Target(source));
				};
			}

			decltype(Operations::destroy) destroy = nullptr;
			if constexpr (!FitsInline<Target>)
				destroy = [](void* _storage) noexcept { delete GetTarget<Target>(_storage); };
			else if constexpr (!std::is_trivially_destructible_v<Target>)
				destroy = [](void* _storage) noexcept { GetTarget<Target>(_storage)->~Target(); };

			return Operations{ invoke, move, copy, destroy };
		}

		template<typename T>
		inline constexpr bool IsDreamFunction = false;
		template<typename Signature>
		inline constexpr bool IsDreamFunction<Function<Signature>> = true;
		template<typename Signature>
		inline constexpr bool IsDreamFunction<UniqueFunction<Signature>> = true;

		template<typename F>
		inline bool IsEmptyFunction(const F& _function) noexcept
		{
			if constexpr (std::is_pointer_v<F> || std::is_member_pointer_v<F>)
				return _function == nullptr;
			else if constexpr (IsDreamFunction<F>)
				return !_function.IsValid();
			else
				return false;
		}
	}

	// ---------------------------------------------------------------- Function

	template<typename Signature>
	template<typename F>
		requires (!std::is_same_v<std::remove_cvref_t<F>, Function<Signature>> && Detail::IsCallableAs<F, Signature>)
	inline Function<Signature>::Function(F&& _function)
	{
		using Target = std::decay_t<F>;
		static_assert(std::is_copy_constructible_v<Target>,
			"Function에는 복사할 수 있는 것만 담을 수 있다. UniquePtr을 담은 람다 등은 UniqueFunction을 사용할 것");

		Base::template Construct<Target, true>(DreamSTL::Forward<F>(_function));
	}

	template<typename Signature>
	inline Function<Signature>::Function(const Function& _other)
		: Base()
	{
		Base::CopyFrom(_other);
	}

	template<typename Signature>
	inline Function<Signature>::Function(Function&& _other) noexcept
	{
		Base::MoveFrom(_other);
	}

	template<typename Signature>
	inline Function<Signature>& Function<Signature>::operator=(const Function& _other)
	{
		// 먼저 복사하므로 복사하다 예외가 나도 원래 것이 남는다
		Function temp(_other);
		return *this = DreamSTL::Move(temp);
	}

	template<typename Signature>
	inline Function<Signature>& Function<Signature>::operator=(Function&& _other) noexcept
	{
		if (this != &_other)
		{
			// _other가 지금 담긴 것 안에 있을 수 있으므로 지우기 전에 꺼낸다
			Function temp(DreamSTL::Move(_other));
			Base::Reset();
			Base::MoveFrom(temp);
		}
		return *this;
	}

	template<typename Signature>
	inline void Function<Signature>::Swap(Function& _other) noexcept
	{
		Function temp(DreamSTL::Move(_other));
		_other = DreamSTL::Move(*this);
		*this = DreamSTL::Move(temp);
	}

	// ---------------------------------------------------------------- UniqueFunction

	template<typename Signature>
	template<typename F>
		requires (!std::is_same_v<std::remove_cvref_t<F>, UniqueFunction<Signature>>
			&& !std::is_same_v<std::remove_cvref_t<F>, Function<Signature>>
			&& Detail::IsCallableAs<F, Signature>)
	inline UniqueFunction<Signature>::UniqueFunction(F&& _function)
	{
		Base::template Construct<std::decay_t<F>, false>(DreamSTL::Forward<F>(_function));
	}

	template<typename Signature>
	inline UniqueFunction<Signature>::UniqueFunction(const Function<Signature>& _other)
	{
		Base::CopyFrom(_other);
	}

	template<typename Signature>
	inline UniqueFunction<Signature>::UniqueFunction(Function<Signature>&& _other) noexcept
	{
		Base::MoveFrom(_other);
	}

	template<typename Signature>
	inline UniqueFunction<Signature>::UniqueFunction(UniqueFunction&& _other) noexcept
	{
		Base::MoveFrom(_other);
	}

	template<typename Signature>
	inline UniqueFunction<Signature>& UniqueFunction<Signature>::operator=(UniqueFunction&& _other) noexcept
	{
		if (this != &_other)
		{
			UniqueFunction temp(DreamSTL::Move(_other));
			Base::Reset();
			Base::MoveFrom(temp);
		}
		return *this;
	}

	template<typename Signature>
	inline void UniqueFunction<Signature>::Swap(UniqueFunction& _other) noexcept
	{
		UniqueFunction temp(DreamSTL::Move(_other));
		_other = DreamSTL::Move(*this);
		*this = DreamSTL::Move(temp);
	}
}
