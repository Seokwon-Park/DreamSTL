#pragma once
#include <cstddef>
#include <functional>    // std::invoke
#include <type_traits>

#include "Core.h"
#include "Utility.h"

namespace DreamTL
{
	template<typename Signature>
	class Function;          // 복사도 된다. 복사할 수 있는 것만 담는다

	template<typename Signature>
	class UniqueFunction;    // 이동만 된다. UniquePtr을 담은 람다처럼 복사할 수 없는 것도 담는다

	namespace Detail
	{
		template<typename Signature>
		class FunctionBase;

		// 담긴 것의 타입을 아는 함수들. 타입마다 하나씩 만들어 두고 FunctionBase는 이 표의 주소만 갖는다.
		// 그래서 FunctionBase 자신은 무엇을 담았는지 몰라도 된다 (타입 소거)
		template<typename R, typename... Args>
		struct FunctionOperations
		{
			R    (*invoke)(void* _storage, Args&&... _args) = nullptr;
			void (*move)(void* _dest, void* _source) noexcept = nullptr;     // 옮기고 원본을 파괴한다. nullptr이면 바이트 복사로 충분하다
			void (*copy)(void* _dest, const void* _source) = nullptr;        // UniqueFunction에 바로 담았으면 nullptr
			void (*destroy)(void* _storage) noexcept = nullptr;              // nullptr이면 할 일이 없다
		};

		// Function과 UniqueFunction이 함께 쓰는 구현. 직접 쓰지 말 것
		//
		// String의 SSO처럼 작은 것은 객체 안에, 큰 것은 힙에 두고 그 주소만 객체 안에 둔다.
		// 객체 안에 두는 조건은 셋이다
		//   - InlineSize(56바이트) 이하
		//   - 정렬이 포인터 이하. 16바이트로 정렬된 SIMD 타입을 담은 람다는 힙으로 간다
		//   - 이동 생성자가 noexcept. const 멤버가 있으면 이동 대신 복사되므로 대개 힙으로 간다
		//     예: const String& name을 [name]으로 담으면 const String이 된다. [name = name]으로 담으면 피할 수 있다
		template<typename R, typename... Args>
		class FunctionBase<R(Args...)>
		{
		public:
			static constexpr std::size_t InlineSize = 56;

			FunctionBase(const FunctionBase&) = delete;
			FunctionBase& operator=(const FunctionBase&) = delete;

			// const인데도 담긴 것의 상태를 바꿀 수 있다 (mutable 람다). std::function과 같다
			R operator()(Args... _args) const;                     // DTL_ASSERT(IsValid())

			[[nodiscard]] bool IsValid() const noexcept { return operations != nullptr; }
			explicit operator bool() const noexcept { return operations != nullptr; }

			void Reset() noexcept;

		protected:
			FunctionBase() noexcept {}                             // = default로 두면 Function()이 storage까지 0으로 채운다
			~FunctionBase() { Reset(); }

			template<typename Target, bool IsCopyable, typename F>
			void Construct(F&& _function);                         // 비어 있을 때만
			void MoveFrom(FunctionBase& _other) noexcept;          // 비어 있을 때만. _other는 빈 상태로
			void CopyFrom(const FunctionBase& _other);             // 비어 있을 때만

		private:
			using Operations = FunctionOperations<R, Args...>;

			template<typename Target>
			static constexpr bool FitsInline = sizeof(Target) <= InlineSize
				&& alignof(Target) <= alignof(void*)
				&& std::is_nothrow_move_constructible_v<Target>;

			template<typename Target>
			[[nodiscard]] static Target* GetTarget(void* _storage) noexcept;

			template<typename Target, bool IsCopyable>
			[[nodiscard]] static constexpr Operations MakeOperations() noexcept;

			template<typename Target, bool IsCopyable>
			static constexpr Operations OperationsFor = MakeOperations<Target, IsCopyable>();

		private:
			alignas(void*) mutable unsigned char storage[InlineSize];   // 담긴 것, 또는 힙에 있는 그것의 주소
			const Operations* operations = nullptr;                     // nullptr이면 비어 있다
		};

		// F를 담아 R(Args...)로 부를 수 있는지
		template<typename F, typename Signature>
		inline constexpr bool IsCallableAs = false;

		template<typename F, typename R, typename... Args>
		inline constexpr bool IsCallableAs<F, R(Args...)> = std::is_invocable_r_v<R, std::decay_t<F>&, Args...>;

		// 부를 수 없는 값: nullptr인 함수 포인터와 멤버 포인터, 비어 있는 다른 Function
		template<typename F>
		[[nodiscard]] bool IsEmptyFunction(const F& _function) noexcept;
	}

	// ---------------------------------------------------------------- Function

	// 부를 수 있는 것(람다, 함수 포인터, 함수 객체)을 타입과 상관없이 담는다: Function<int(float)> f = [](float) { return 1; };
	template<typename Signature>
	class Function : private Detail::FunctionBase<Signature>
	{
		using Base = Detail::FunctionBase<Signature>;
		friend class UniqueFunction<Signature>;                    // 담긴 것을 그대로 넘겨주기 위해

	public:
		Function() noexcept {}
		Function(std::nullptr_t) noexcept {}

		// is_same 조건은 복사, 이동 생성자를 가로채지 않게 한다
		template<typename F>
			requires (!std::is_same_v<std::remove_cvref_t<F>, Function<Signature>> && Detail::IsCallableAs<F, Signature>)
		Function(F&& _function);

		Function(const Function& _other);                          // 담긴 것도 복사된다
		Function(Function&& _other) noexcept;                      // _other는 빈 상태로
		~Function() = default;

		Function& operator=(const Function& _other);
		Function& operator=(Function&& _other) noexcept;

		using Base::operator();
		using Base::IsValid;
		using Base::operator bool;
		using Base::Reset;

		void Swap(Function& _other) noexcept;
	};

	// ---------------------------------------------------------------- UniqueFunction

	// Function과 같지만 이동만 된다. 한 번 넘겨주고 부르는 명령이나 콜백에 쓴다
	template<typename Signature>
	class UniqueFunction : private Detail::FunctionBase<Signature>
	{
		using Base = Detail::FunctionBase<Signature>;

	public:
		UniqueFunction() noexcept {}
		UniqueFunction(std::nullptr_t) noexcept {}

		template<typename F>
			requires (!std::is_same_v<std::remove_cvref_t<F>, UniqueFunction<Signature>>
				&& !std::is_same_v<std::remove_cvref_t<F>, Function<Signature>>
				&& Detail::IsCallableAs<F, Signature>)
		UniqueFunction(F&& _function);

		// Function을 다시 감싸지 않고 담긴 것을 그대로 가져온다. 반대 방향은 복사할 수 없는 것이 들어 있을 수 있어 안 된다
		UniqueFunction(const Function<Signature>& _other);
		UniqueFunction(Function<Signature>&& _other) noexcept;

		UniqueFunction(const UniqueFunction&) = delete;
		UniqueFunction(UniqueFunction&& _other) noexcept;          // _other는 빈 상태로
		~UniqueFunction() = default;

		UniqueFunction& operator=(const UniqueFunction&) = delete;
		UniqueFunction& operator=(UniqueFunction&& _other) noexcept;

		using Base::operator();
		using Base::IsValid;
		using Base::operator bool;
		using Base::Reset;

		void Swap(UniqueFunction& _other) noexcept;
	};
}

#include "Function.inl"
