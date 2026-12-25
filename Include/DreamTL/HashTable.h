#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>

#include "Array.h"
#include "Core.h"
#include "DefaultAllocator.h"
#include "Utility.h"

namespace DreamTL
{
	// Add / Emplace의 결과. auto [iterator, isAdded] = map.Add(key, value); 처럼 받을 수 있다
	template<typename IteratorType>
	struct HashAddResult
	{
		IteratorType iterator;   // 새로 넣은 원소, 또는 이미 있던 원소
		bool isAdded;            // false면 이미 있어서 아무것도 바꾸지 않았음
	};

	// HashMap과 HashSet이 함께 쓰는 내부 구현. 직접 쓰지 말 것
	//
	// 원소는 entries에 빈틈없이 모아 두고, 해시 표(buckets)에는 원소의 번호만 넣는다.
	// 표는 열린 주소법(로빈후드 + 뒤로 당기는 삭제)이라 두 배열 모두 메모리가 이어져 있다.
	//
	// 원소를 표에 직접 넣지 않은 이유
	//   - 로빈후드는 넣고 지울 때 이웃을 밀어낸다. 표에는 8바이트짜리 번호만 있어 큰 원소도 싸게 옮긴다
	//   - 표를 다시 만들어도 원소는 움직이지 않는다. 원소는 entries가 재할당되거나 무언가를 지울 때만 움직인다
	//   - 순회가 배열 순회와 같다. 지운 적이 없으면 순서도 넣은 순서 그대로다
	// 대신 찾을 때 메모리를 한 번 더 따라가고, 지울 때 마지막 원소의 자리도 고쳐야 한다
	//
	// 문자열처럼 해시 계산이 비싼 키는 해시를 hashes에 저장해 둔다. 표를 키우거나 원소를 지울 때 다시 계산하지 않는다
	//
	// EntryKey는 원소에서 키를 꺼내는 타입: static const Key& Get(const Entry&)
	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	class HashTable
	{
	public:
		// 타입
		using AllocatorType = Allocator;
		using SizeType = typename Allocator::SizeType;

		static constexpr SizeType InvalidIndex = Array<Entry, Allocator>::InvalidIndex;

	public:
		// 생성 / 소멸 (복사, 이동, 소멸은 Array가 하는 그대로)
		HashTable() = default;
		explicit HashTable(const AllocatorType& _allocator);
		HashTable(const Hash& _hash, const KeyEqual& _keyEqual, const AllocatorType& _allocator);

		// 원소 접근
		[[nodiscard]] Entry* Data() noexcept { return entries.Data(); }
		[[nodiscard]] const Entry* Data() const noexcept { return entries.Data(); }

		// 크기 / 용량
		[[nodiscard]] SizeType Size() const noexcept { return entries.Size(); }
		[[nodiscard]] SizeType Capacity() const noexcept { return entries.Capacity(); }
		[[nodiscard]] bool     IsEmpty() const noexcept { return entries.IsEmpty(); }

		void Reserve(SizeType _count);
		void Clear() noexcept;

		// 추가. _key가 없을 때만 Entry(_args...)를 만든다
		template<typename... Args>
		HashAddResult<SizeType> Emplace(const Key& _key, Args&&... _args);

		// 제거. 빈 자리는 마지막 원소로 채운다
		bool Remove(const Key& _key);
		void RemoveAt(SizeType _index);

		// 검색
		[[nodiscard]] SizeType Find(const Key& _key) const;      // 없으면 InvalidIndex

		// 기타
		void Swap(HashTable& _other) noexcept;
		[[nodiscard]] const AllocatorType& GetAllocator() const noexcept { return entries.GetAllocator(); }

	private:
		// 표의 한 칸. info의 위 24비트는 (원래 자리에서 떨어진 거리 + 1), 아래 8비트는 해시 조각. 0이면 빈 칸
		// 둘을 한 정수에 넣으면 비교 한 번으로 거리 순서와 해시 조각을 함께 볼 수 있다
		struct Bucket
		{
			std::uint32_t info;
			SizeType index;
		};

		static constexpr std::uint32_t DistanceOne = 1u << 8;
		static constexpr std::uint32_t FingerprintMask = DistanceOne - 1;
		static constexpr SizeType MinBucketCount = 8;

		// 표 뒤에 붙이는 여분의 칸. 맨 앞 칸들의 복사본이라, 어느 칸에서 시작해도 네 칸을 이어서 읽을 수 있다
		static constexpr SizeType PaddingCount = 3;

		// 정수, 포인터, enum, 실수는 다시 계산하는 편이 싸므로 저장하지 않는다
		static constexpr bool StoresHash = !std::is_scalar_v<Key>;

		// 저장하지 않을 때 hashes 대신 들어가는 빈 타입
		struct NoHashes
		{
			NoHashes() = default;
			explicit NoHashes(const AllocatorType&) noexcept {}
		};

		// 내부 헬퍼
		[[nodiscard]] std::uint32_t MixedHash(const Key& _key) const;
		[[nodiscard]] std::uint32_t HashOf(SizeType _index) const;    // entries[_index]의 MixedHash. 저장해 두었으면 그 값
		[[nodiscard]] static std::uint32_t FirstInfo(std::uint32_t _hash) noexcept;
		[[nodiscard]] static std::uint32_t NextInfo(std::uint32_t _info) noexcept;
		[[nodiscard]] SizeType BucketCount() const noexcept;          // 여분을 뺀 칸 수. 0 또는 2의 거듭제곱
		[[nodiscard]] SizeType FirstBucket(std::uint32_t _hash) const noexcept;
		[[nodiscard]] SizeType NextBucket(SizeType _bucket) const noexcept;

		[[nodiscard]] static constexpr SizeType MaxSizeFor(SizeType _bucketCount) noexcept;   // 최대 75%까지 채운다
		[[nodiscard]] SizeType FindBucket(const Key& _key) const;     // _key가 있는 칸. 없으면 InvalidIndex
		[[nodiscard]] SizeType FindBucketOf(SizeType _index) const;   // entries[_index]를 가리키는 칸

		void Rehash(SizeType _bucketCount);                           // 표만 다시 만든다. 원소는 움직이지 않음
		void SetBucket(SizeType _bucket, Bucket _value) noexcept;     // 표에 쓰는 유일한 함수. 여분의 복사본도 맞춘다
		void PlaceBucket(Bucket _new, SizeType _bucket) noexcept;     // _bucket에 넣고 나머지를 한 칸씩 민다
		void RemoveBucket(SizeType _bucket);                          // 칸과 그 칸이 가리키는 원소를 지운다

	private:
		Array<Entry, Allocator>  entries;
		Array<Bucket, Allocator> buckets;      // 크기는 0 또는 BucketCount() + PaddingCount
		DTL_NO_UNIQUE_ADDRESS std::conditional_t<StoresHash, Array<std::uint32_t, Allocator>, NoHashes> hashes;   // hashes[i]는 entries[i]의 해시
		DTL_NO_UNIQUE_ADDRESS Hash     hash;
		DTL_NO_UNIQUE_ADDRESS KeyEqual keyEqual;
	};
}

#include "HashTable.inl"
