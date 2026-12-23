#pragma once

#include "ReverseIterator.h"

namespace DreamSTL
{
	template<typename Iterator>
	constexpr typename ReverseIterator<Iterator>::reference ReverseIterator<Iterator>::operator*() const noexcept
	{
		Iterator previous = base;
		return *--previous;
	}

	template<typename Iterator>
	constexpr typename ReverseIterator<Iterator>::pointer ReverseIterator<Iterator>::operator->() const noexcept
	{
		Iterator previous = base;
		--previous;
		if constexpr (std::is_pointer_v<Iterator>)
			return previous;
		else
			return previous.operator->();
	}

	template<typename Iterator>
	constexpr typename ReverseIterator<Iterator>::reference ReverseIterator<Iterator>::operator[](difference_type _offset) const noexcept requires IsRandomAccess
	{
		return *(*this + _offset);
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator>& ReverseIterator<Iterator>::operator++() noexcept
	{
		--base;
		return *this;
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator> ReverseIterator<Iterator>::operator++(int) noexcept
	{
		ReverseIterator tmp = *this;
		--base;
		return tmp;
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator>& ReverseIterator<Iterator>::operator--() noexcept
	{
		++base;
		return *this;
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator> ReverseIterator<Iterator>::operator--(int) noexcept
	{
		ReverseIterator tmp = *this;
		++base;
		return tmp;
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator>& ReverseIterator<Iterator>::operator+=(difference_type _offset) noexcept requires IsRandomAccess
	{
		base -= _offset;
		return *this;
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator>& ReverseIterator<Iterator>::operator-=(difference_type _offset) noexcept requires IsRandomAccess
	{
		base += _offset;
		return *this;
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator> ReverseIterator<Iterator>::operator+(difference_type _offset) const noexcept requires IsRandomAccess
	{
		return ReverseIterator(base - _offset);
	}

	template<typename Iterator>
	constexpr ReverseIterator<Iterator> ReverseIterator<Iterator>::operator-(difference_type _offset) const noexcept requires IsRandomAccess
	{
		return ReverseIterator(base + _offset);
	}

	template<typename Range>
	constexpr auto Reversed(Range& _range) noexcept
	{
		using Iterator = decltype(std::begin(_range));
		return Detail::ReversedRange<Iterator>{ ReverseIterator<Iterator>(std::end(_range)), ReverseIterator<Iterator>(std::begin(_range)) };
	}
}
