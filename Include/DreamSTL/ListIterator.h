#pragma once
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>

#include "Core.h"

namespace DreamSTL
{
	struct ListNodeBase
	{
		ListNodeBase* prev = this;
		ListNodeBase* next = this;
	};

	template<typename T>
	struct ListNode : ListNodeBase
	{
		T value;

		template<typename... Args>
		explicit ListNode(Args&&... _args);
	};

	template<typename T>
	class ListIterator
	{
	public:
		using iterator_concept = std::bidirectional_iterator_tag;
		using iterator_category = std::bidirectional_iterator_tag;
		using value_type = std::remove_cv_t<T>;
		using difference_type = std::ptrdiff_t;
		using pointer = T*;
		using reference = T&;

	private:
		using NodeType = ListNode<value_type>;

	public:
		// 생성
		ListIterator() noexcept = default;
		explicit ListIterator(ListNodeBase* _node) noexcept : node(_node) {};

		// Iterator -> ConstIterator 변환만 허용
		template<typename U>
			requires std::is_same_v<const U, T>
		ListIterator(const ListIterator<U>& _other) noexcept : node(_other.GetNode()) {};

		ListIterator(const ListIterator&) noexcept = default;
		ListIterator& operator=(const ListIterator&) noexcept = default;

		// 역참조
		[[nodiscard]] reference operator*() const noexcept;     // static_cast<NodeType*>(node)->value
		[[nodiscard]] pointer   operator->() const noexcept;

		// 증감 (양방향이라 +, -, [], <=>는 없음)
		ListIterator& operator++() noexcept;                   // node = node->next
		ListIterator  operator++(int) noexcept;
		ListIterator& operator--() noexcept;                   // node = node->prev
		ListIterator  operator--(int) noexcept;

		// 비교 (!=는 자동 생성)
		template<typename U>
			requires std::is_same_v<std::remove_const_t<T>, std::remove_const_t<U>>
		[[nodiscard]] bool operator==(const ListIterator<U>& _other) const noexcept;

		// 내부 노드 (List가 Insert/RemoveAt에서 사용)
		[[nodiscard]] ListNodeBase* GetNode() const noexcept { return node; }

	private:
		ListNodeBase* node = nullptr;
	};

	static_assert(std::bidirectional_iterator<ListIterator<int>>);
	static_assert(std::bidirectional_iterator<ListIterator<const int>>);
}

#include "ListIterator.inl"