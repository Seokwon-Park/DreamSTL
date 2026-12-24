#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>    // std::hash
#include <type_traits>
#include <utility>

#include "Core.h"
#include "UniquePtr.h"
#include "Utility.h"

namespace DreamSTL
{
	// ---------------------------------------------------------------- 제어 블록

	// 참조 카운트와 "객체를 어떻게 지울지"를 담는다. 같은 객체를 공유하는 SharedPtr/WeakPtr는 모두 이 블록 하나를 가리킨다.
	// 지우는 방법이 여기 있으므로 SharedPtr<Derived>를 SharedPtr<Base>로 바꿔도 만들 때의 타입으로 삭제된다.
	class SharedControlBlock
	{
	public:
		using CountType = std::uint32_t;

		SharedControlBlock() noexcept = default;
		SharedControlBlock(const SharedControlBlock&) = delete;
		SharedControlBlock& operator=(const SharedControlBlock&) = delete;

		void AddStrong() noexcept;                      // 이미 강한 참조를 가진 쪽만 부를 수 있다
		[[nodiscard]] bool TryAddStrong() noexcept;     // 0이면 실패한다 (WeakPtr::Lock)
		void ReleaseStrong() noexcept;                  // 마지막이면 객체를 소멸시킨다

		void AddWeak() noexcept;
		void ReleaseWeak() noexcept;                    // 마지막이면 블록을 해제한다

		[[nodiscard]] CountType StrongCount() const noexcept { return strong.load(std::memory_order_relaxed); }

	protected:
		~SharedControlBlock() = default;                // 부모로 delete하지 않는다. 해제는 DestroySelf가 한다

	private:
		virtual void DestroyObject() noexcept = 0;
		virtual void DestroySelf() noexcept = 0;

	private:
		std::atomic<CountType> strong{ 1 };
		std::atomic<CountType> weak{ 1 };               // WeakPtr 개수 + (강한 참조가 하나라도 있으면 1)
	};

	// 따로 할당된 객체를 가리키는 블록. T*나 UniquePtr에서 만들 때 쓴다
	template<typename T, typename Deleter>
	class SharedPointerBlock final : public SharedControlBlock
	{
	public:
		SharedPointerBlock(T* _ptr, Deleter&& _deleter) noexcept;

	private:
		void DestroyObject() noexcept override;
		void DestroySelf() noexcept override;

	private:
		T* ptr;
		DS_NO_UNIQUE_ADDRESS Deleter deleter;
	};

#if defined(_MSC_VER)
	#pragma warning(push)
	#pragma warning(disable : 4324)    // 과정렬 타입이면 블록에 패딩이 생긴다. 의도한 것이다
#endif

	// 객체를 안에 품은 블록. MakeShared가 쓴다.
	// 블록의 정렬은 T의 정렬을 따라가고, new가 과정렬 타입이면 정렬 버전 할당 함수를 알아서 고른다.
	template<typename T>
	class SharedObjectBlock final : public SharedControlBlock
	{
	public:
		template<typename... Args>
		explicit SharedObjectBlock(Args&&... _args);
		~SharedObjectBlock() {}                         // object는 DestroyObject에서 이미 소멸했다

		[[nodiscard]] T* Object() noexcept;

	private:
		void DestroyObject() noexcept override;
		void DestroySelf() noexcept override;

	private:
		union { T object; };                            // 객체가 블록보다 먼저 죽으므로 자동 소멸을 막는다
	};

#if defined(_MSC_VER)
	#pragma warning(pop)
#endif

	// ---------------------------------------------------------------- SharedPtr

	template<typename T>
	class WeakPtr;

	// 객체 하나를 여럿이 함께 소유하는 포인터. 마지막 SharedPtr가 사라질 때 객체를 삭제한다.
	//
	// 스레드: 서로 다른 SharedPtr가 같은 객체를 공유하는 것은 안전하다.
	// SharedPtr 변수 "하나"를 여러 스레드가 동시에 고치는 것과, 객체 자체에 대한 접근은 보호하지 않는다.
	template<typename T>
	class SharedPtr
	{
		static_assert(!std::is_array_v<T>, "배열은 지원하지 않는다. DreamSTL::Array를 사용할 것");

	public:
		using ElementType = T;
		using Pointer = T*;
		using WeakType = WeakPtr<T>;
		using CountType = SharedControlBlock::CountType;

	public:
		// 생성 / 소멸
		constexpr SharedPtr() noexcept = default;
		constexpr SharedPtr(std::nullptr_t) noexcept {}

		// 삭제는 T가 아니라 넘겨받은 U로 한다. DefaultDelete를 쓰므로 U의 DeferredDestroy를 따른다.
		// nullptr이면 제어 블록을 만들지 않고, 삭제자도 부르지 않는다 (std::shared_ptr와 다른 점)
		template<typename U>
			requires std::is_convertible_v<U*, T*>
		explicit SharedPtr(U* _ptr);

		template<typename U, typename Deleter>
			requires (std::is_convertible_v<U*, T*> && std::is_invocable_v<Deleter&, U*>)
		SharedPtr(U* _ptr, Deleter _deleter);

		// UniquePtr에서 소유권을 넘겨받는다. 삭제자도 같이 넘어온다. 할당에 실패하면 _other가 그대로 소유한다
		template<typename U, typename Deleter>
			requires std::is_convertible_v<U*, T*>
		SharedPtr(UniquePtr<U, Deleter>&& _other);

		SharedPtr(const SharedPtr& _other) noexcept;
		SharedPtr(SharedPtr&& _other) noexcept;             // 카운트를 건드리지 않는다. _other는 nullptr

		// SharedPtr<Derived> -> SharedPtr<Base> 변환 허용
		template<typename U>
			requires std::is_convertible_v<U*, T*>
		SharedPtr(const SharedPtr<U>& _other) noexcept;

		template<typename U>
			requires std::is_convertible_v<U*, T*>
		SharedPtr(SharedPtr<U>&& _other) noexcept;

		// 별칭: _owner의 수명을 공유하면서 _ptr를 가리킨다 (멤버를 가리키거나 포인터를 캐스팅할 때).
		// _ptr가 nullptr이어도 수명은 공유한다. _owner가 비어 있으면 아무것도 소유하지 않고 가리키기만 한다
		template<typename U>
		SharedPtr(const SharedPtr<U>& _owner, Pointer _ptr) noexcept;

		template<typename U>
		SharedPtr(SharedPtr<U>&& _owner, Pointer _ptr) noexcept;

		~SharedPtr();

		// 다른 타입이나 UniquePtr는 위의 변환 생성자를 거쳐서 대입된다
		SharedPtr& operator=(const SharedPtr& _other) noexcept;
		SharedPtr& operator=(SharedPtr&& _other) noexcept;
		SharedPtr& operator=(std::nullptr_t) noexcept;      // Reset()

		// 접근
		[[nodiscard]] std::add_lvalue_reference_t<T> operator*() const noexcept;    // DS_ASSERT(IsValid())
		[[nodiscard]] Pointer operator->() const noexcept;                          // DS_ASSERT(IsValid())
		[[nodiscard]] Pointer Get() const noexcept { return ptr; }

		[[nodiscard]] bool IsValid() const noexcept { return ptr != nullptr; }
		explicit operator bool() const noexcept { return ptr != nullptr; }

		// 다른 스레드가 같이 쓰고 있으면 읽는 순간 이미 옛날 값일 수 있다. 디버깅용으로만 쓸 것
		[[nodiscard]] CountType UseCount() const noexcept;

		// 소유권 조작
		void Reset() noexcept;

		template<typename U>
			requires std::is_convertible_v<U*, T*>
		void Reset(U* _ptr);

		template<typename U, typename Deleter>
			requires (std::is_convertible_v<U*, T*> && std::is_invocable_v<Deleter&, U*>)
		void Reset(U* _ptr, Deleter _deleter);

		void Swap(SharedPtr& _other) noexcept;

	private:
		template<typename U>
		friend class SharedPtr;
		template<typename U>
		friend class WeakPtr;
		template<typename U, typename... Args>
		friend SharedPtr<U> MakeShared(Args&&... _args);

		// 이미 올려 둔 강한 참조 하나를 그대로 넘겨받는다
		[[nodiscard]] static SharedPtr Adopt(Pointer _ptr, SharedControlBlock* _control) noexcept;

	private:
		Pointer ptr = nullptr;
		SharedControlBlock* control = nullptr;
	};

	// ---------------------------------------------------------------- WeakPtr

	// 객체를 소유하지 않고 지켜보기만 하는 포인터. 쓰려면 Lock()으로 SharedPtr를 얻어야 한다.
	template<typename T>
	class WeakPtr
	{
		static_assert(!std::is_array_v<T>, "배열은 지원하지 않는다. DreamSTL::Array를 사용할 것");

	public:
		using ElementType = T;
		using Pointer = T*;

	public:
		// 생성 / 소멸
		constexpr WeakPtr() noexcept = default;

		WeakPtr(const WeakPtr& _other) noexcept;
		WeakPtr(WeakPtr&& _other) noexcept;

		template<typename U>
			requires std::is_convertible_v<U*, T*>
		WeakPtr(const SharedPtr<U>& _shared) noexcept;

		template<typename U>
			requires std::is_convertible_v<U*, T*>
		WeakPtr(const WeakPtr<U>& _other) noexcept;

		template<typename U>
			requires std::is_convertible_v<U*, T*>
		WeakPtr(WeakPtr<U>&& _other) noexcept;

		~WeakPtr();

		WeakPtr& operator=(const WeakPtr& _other) noexcept;
		WeakPtr& operator=(WeakPtr&& _other) noexcept;

		// 객체가 살아 있으면 함께 소유하는 SharedPtr를, 아니면 빈 SharedPtr를 돌려준다
		[[nodiscard]] SharedPtr<T> Lock() const noexcept;

		// true면 확실히 죽은 것이다. false는 바로 다음 순간 달라질 수 있으니 쓰려면 Lock()을 부를 것
		[[nodiscard]] bool IsExpired() const noexcept;

		void Reset() noexcept;
		void Swap(WeakPtr& _other) noexcept;

	private:
		template<typename U>
		friend class WeakPtr;

		template<typename U>
		[[nodiscard]] static Pointer ConvertPointer(const WeakPtr<U>& _other) noexcept;

	private:
		Pointer ptr = nullptr;                          // 객체가 죽은 뒤에는 역참조하면 안 된다
		SharedControlBlock* control = nullptr;
	};

	// ---------------------------------------------------------------- 생성 헬퍼 / 비교

	// 객체와 제어 블록을 한 번에 할당한다.
	//
	// 주의 1: 객체가 제어 블록 안에 있어 따로 delete할 수 없다. 그래서 T에 DeferredDestroy가 있어도 부르지 않고
	//         마지막 SharedPtr가 사라질 때 그 자리에서 소멸시킨다. 삭제를 미뤄야 하는 타입(GPU 리소스 등)은
	//         MakeUnique로 만들어 SharedPtr로 옮길 것.
	// 주의 2: 객체는 제때 소멸하지만 메모리는 마지막 WeakPtr까지 사라져야 해제된다.
	template<typename T, typename... Args>
	[[nodiscard]] SharedPtr<T> MakeShared(Args&&... _args);

	template<typename T1, typename T2>
	[[nodiscard]] bool operator==(const SharedPtr<T1>& _lhs, const SharedPtr<T2>& _rhs) noexcept;

	template<typename T>
	[[nodiscard]] bool operator==(const SharedPtr<T>& _lhs, std::nullptr_t) noexcept;
}

// 해시 컨테이너의 키로 쓸 수 있게 한다. ==와 맞게 가리키는 주소로 계산한다
template<typename T>
struct std::hash<DreamSTL::SharedPtr<T>>
{
	[[nodiscard]] std::size_t operator()(const DreamSTL::SharedPtr<T>& _ptr) const noexcept;
};

#include "SharedPtr.inl"
