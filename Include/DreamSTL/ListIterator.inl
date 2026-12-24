#pragma once

#include "ListIterator.h"

namespace DreamSTL
{
	template<typename T>
	template<typename ...Args>
	inline ListNode<T>::ListNode(Args && ..._args)
		:value(DreamSTL::Forward<Args>(_args)...)
	{
	}

	template<typename T>
	inline ListIterator<T>::reference ListIterator<T>::operator*() const noexcept
	{
		DS_ASSERT(node != nullptr);
		return static_cast<NodeType*>(node)->value;
	}
	template<typename T>
	inline ListIterator<T>::pointer ListIterator<T>::operator->() const noexcept
	{
		return &static_cast<NodeType*>(node)->value;
	}
	template<typename T>
	inline ListIterator<T>& ListIterator<T>::operator++() noexcept
	{
		node = node->next;
		return *this;
	}
	template<typename T>
	inline ListIterator<T> ListIterator<T>::operator++(int) noexcept
	{
		ListIterator tmp = *this;
		node = node->next;
		return tmp;
	}
	template<typename T>
	inline ListIterator<T>& ListIterator<T>::operator--() noexcept
	{
		node = node->prev;
		return *this;
	}
	template<typename T>
	inline ListIterator<T> ListIterator<T>::operator--(int) noexcept
	{
		ListIterator tmp = *this;
		node = node->prev;
		return tmp;
	}

	template<typename T>
	template<typename U>
		requires std::is_same_v<std::remove_const_t<T>, std::remove_const_t<U>>
	inline bool ListIterator<T>::operator==(const ListIterator<U>& _other) const noexcept
	{
		return node == _other.GetNode();
	}
}