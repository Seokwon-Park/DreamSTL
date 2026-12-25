#pragma once
#include <bit>

#include "Algorithm.h"    // DTL_HAS_SSE2
#include "HashTable.h"

namespace DreamTL
{
	// ---------------------------------------------------------------- 생성 / 소멸

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::HashTable(const AllocatorType& _allocator)
		: entries(_allocator), buckets(_allocator), hashes(_allocator)
	{
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::HashTable(const Hash& _hash, const KeyEqual& _keyEqual, const AllocatorType& _allocator)
		: entries(_allocator), buckets(_allocator), hashes(_allocator), hash(_hash), keyEqual(_keyEqual)
	{
	}

	// ---------------------------------------------------------------- 크기 / 용량

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Reserve(SizeType _count)
	{
		entries.Reserve(_count);
		if constexpr (StoresHash) hashes.Reserve(_count);

		SizeType bucketCount = buckets.IsEmpty() ? MinBucketCount : BucketCount();
		while (MaxSizeFor(bucketCount) < _count)
		{
			DTL_ASSERT(bucketCount <= InvalidIndex / 2);
			bucketCount *= 2;
		}

		if (bucketCount > BucketCount())
		{
			Rehash(bucketCount);
		}
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Clear() noexcept
	{
		if (entries.IsEmpty()) return;

		entries.Clear();
		if constexpr (StoresHash) hashes.Clear();

		// 용량 안에서 다시 채우므로 할당은 없다
		const SizeType tableSize = buckets.Size();
		buckets.Clear();
		buckets.Resize(tableSize);
	}

	// ---------------------------------------------------------------- 추가

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	template<typename... Args>
	inline HashAddResult<typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType> HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Emplace(const Key& _key, Args&&... _args)
	{
		const std::uint32_t hashValue = MixedHash(_key);
		SizeType bucket = 0;
		std::uint32_t info = 0;

		if (!buckets.IsEmpty())
		{
			const Bucket* table = buckets.Data();
			const Entry* data = entries.Data();
			bucket = FirstBucket(hashValue);
			info = FirstInfo(hashValue);

			// 같은 키가 있었다면 여기보다 앞에 있어야 하는 칸을 만나면 멈춘다. 그 칸이 새 원소의 자리다
			while (info <= table[bucket].info)
			{
				const Bucket& current = table[bucket];
				if (info == current.info && keyEqual(EntryKey::Get(data[current.index]), _key))
				{
					return { current.index, false };
				}
				info = NextInfo(info);
				bucket = NextBucket(bucket);
			}
		}

		// _args가 이 표 안의 원소를 가리킬 수 있다. Array::Emplace는 새 원소를 먼저 만들고 옛 원소를 옮기므로 안전하다
		// 이 줄 뒤로는 _key가 가리키던 곳이 해제됐을 수 있어 _key를 쓰면 안 된다
		const SizeType index = entries.Size();
		entries.Emplace(DreamTL::Forward<Args>(_args)...);
		if constexpr (StoresHash) hashes.Add(hashValue);

		if (entries.Size() > MaxSizeFor(BucketCount()))
		{
			DTL_ASSERT(BucketCount() <= InvalidIndex / 2);
			Rehash(buckets.IsEmpty() ? MinBucketCount : BucketCount() * 2);   // 방금 넣은 원소도 함께 들어간다
		}
		else
		{
			PlaceBucket({ info, index }, bucket);
		}
		return { index, true };
	}

	// ---------------------------------------------------------------- 제거

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline bool HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Remove(const Key& _key)
	{
		const SizeType bucket = FindBucket(_key);
		if (bucket == InvalidIndex) return false;

		RemoveBucket(bucket);
		return true;
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::RemoveAt(SizeType _index)
	{
		DTL_ASSERT(_index < entries.Size());

		RemoveBucket(FindBucketOf(_index));
	}

	// ---------------------------------------------------------------- 검색

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Find(const Key& _key) const
	{
		const SizeType bucket = FindBucket(_key);
		return bucket == InvalidIndex ? InvalidIndex : buckets.Data()[bucket].index;
	}

	// ---------------------------------------------------------------- 기타

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Swap(HashTable& _other) noexcept
	{
		entries.Swap(_other.entries);
		buckets.Swap(_other.buckets);
		if constexpr (StoresHash) hashes.Swap(_other.hashes);
		DreamTL::Swap(hash, _other.hash);
		DreamTL::Swap(keyEqual, _other.keyEqual);
	}

	// ---------------------------------------------------------------- 내부 헬퍼

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline std::uint32_t HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::MixedHash(const Key& _key) const
	{
		// std::hash<int>가 값을 그대로 돌려주는 라이브러리도 있고, 포인터는 아래 비트가 늘 0이다.
		// 표의 자리는 아래 비트로 정하므로, 곱해서 위로 모인 정보를 다시 아래로 내린다
		std::uint64_t value = static_cast<std::uint64_t>(hash(_key));
		value ^= value >> 32;
		value *= 0x9E3779B97F4A7C15ull;
		value ^= value >> 32;
		return static_cast<std::uint32_t>(value);
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline std::uint32_t HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::HashOf(SizeType _index) const
	{
		if constexpr (StoresHash)
			return hashes.Data()[_index];
		else
			return MixedHash(EntryKey::Get(entries.Data()[_index]));
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline std::uint32_t HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::FirstInfo(std::uint32_t _hash) noexcept
	{
		// 자리는 아래 비트로 정했으니 조각은 맨 위 비트에서 가져와야 서로 겹치지 않는다.
		// 칸이 1600만 개를 넘으면 조금씩 겹치는데, 키 비교가 늘 뿐 결과는 맞다
		return DistanceOne | (_hash >> 24);
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline std::uint32_t HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::NextInfo(std::uint32_t _info) noexcept
	{
		// 한 자리에 1600만 개가 몰려야 넘친다. 그 정도면 해시 함수가 잘못된 것이다
		DTL_ASSERT(_info <= ~DistanceOne);
		return _info + DistanceOne;
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::BucketCount() const noexcept
	{
		return buckets.IsEmpty() ? 0 : buckets.Size() - PaddingCount;
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::FirstBucket(std::uint32_t _hash) const noexcept
	{
		return static_cast<SizeType>(_hash) & (buckets.Size() - PaddingCount - 1);
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::NextBucket(SizeType _bucket) const noexcept
	{
		return (_bucket + 1) & (buckets.Size() - PaddingCount - 1);
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	constexpr typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::MaxSizeFor(SizeType _bucketCount) noexcept
	{
		return _bucketCount - _bucketCount / 4;
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::FindBucket(const Key& _key) const
	{
		if (entries.IsEmpty()) return InvalidIndex;

		const std::uint32_t hashValue = MixedHash(_key);
		const Bucket* table = buckets.Data();
		const Entry* data = entries.Data();
		SizeType bucket = FirstBucket(hashValue);
		std::uint32_t info = FirstInfo(hashValue);

#if DTL_HAS_SSE2
		// 네 칸을 한꺼번에 비교한다. 몇 번째 칸에서 끝날지는 키마다 달라 CPU가 분기를 예측하기 어려운데,
		// 묶어서 보면 대부분 첫 묶음에서 끝나므로 예측이 쉬워진다. 표의 끝을 넘는 칸은 여분에 있는 복사본을 읽는다
		if constexpr (sizeof(Bucket) == 8)
		{
			const SizeType mask = BucketCount() - 1;
			while (true)
			{
				// [info, index] 네 쌍에서 info만 모은다
				const __m128 low = _mm_loadu_ps(reinterpret_cast<const float*>(table + bucket));
				const __m128 high = _mm_loadu_ps(reinterpret_cast<const float*>(table + bucket + 2));
				const __m128i infos = _mm_castps_si128(_mm_shuffle_ps(low, high, _MM_SHUFFLE(2, 0, 2, 0)));

				// 한 칸 갈 때마다 거리가 1씩 늘어난다
				constexpr int Step = static_cast<int>(DistanceOne);
				const __m128i wanted = _mm_add_epi32(_mm_set1_epi32(static_cast<int>(info)), _mm_setr_epi32(0, Step, Step * 2, Step * 3));

				unsigned same = static_cast<unsigned>(_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(infos, wanted))));
				for (; same != 0; same &= same - 1)   // 가장 아래의 1을 하나씩 지운다
				{
					const SizeType found = bucket + static_cast<SizeType>(std::countr_zero(same));
					if (keyEqual(EntryKey::Get(data[table[found].index]), _key))
						return found & mask;
				}

				// 멈춰야 하는 칸이 하나라도 있으면 그 뒤에는 있을 수 없다. 빈 칸도 info가 0이라 여기에 걸린다
				if (_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(wanted, infos))) != 0)
					return InvalidIndex;

				info += DistanceOne * 4;
				bucket = (bucket + 4) & mask;
			}
		}
		else
#endif
		{
			// 빈 칸은 info가 0이라 따로 검사하지 않아도 멈춘다. 빈 칸은 항상 25% 이상 있다
			while (info <= table[bucket].info)
			{
				const Bucket& current = table[bucket];
				if (info == current.info && keyEqual(EntryKey::Get(data[current.index]), _key))
				{
					return bucket;
				}
				info = NextInfo(info);
				bucket = NextBucket(bucket);
			}
			return InvalidIndex;
		}
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline typename HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SizeType HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::FindBucketOf(SizeType _index) const
	{
		// 번호로 찾으므로 키 비교가 필요 없다. 표 안에 반드시 있으니 빈 칸을 만나기 전에 끝난다
		const Bucket* table = buckets.Data();
		SizeType bucket = FirstBucket(HashOf(_index));
		while (table[bucket].index != _index)
		{
			DTL_ASSERT(table[bucket].info != 0);
			bucket = NextBucket(bucket);
		}
		return bucket;
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::Rehash(SizeType _bucketCount)
	{
		// 비운 다음 늘려야 옛 칸을 복사하지 않는다
		buckets.Clear();
		buckets.Resize(_bucketCount + PaddingCount);

		const Bucket* table = buckets.Data();
		for (SizeType i = 0; i < entries.Size(); ++i)
		{
			const std::uint32_t hashValue = HashOf(i);
			SizeType bucket = FirstBucket(hashValue);
			std::uint32_t info = FirstInfo(hashValue);

			// 키가 모두 다르다는 것을 알고 있으므로 비교하지 않는다
			while (info < table[bucket].info)
			{
				info = NextInfo(info);
				bucket = NextBucket(bucket);
			}
			PlaceBucket({ info, i }, bucket);
		}
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::SetBucket(SizeType _bucket, Bucket _value) noexcept
	{
		Bucket* table = buckets.Data();
		table[_bucket] = _value;
		if (_bucket < PaddingCount)
		{
			table[BucketCount() + _bucket] = _value;
		}
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::PlaceBucket(Bucket _new, SizeType _bucket) noexcept
	{
		const Bucket* table = buckets.Data();
		while (table[_bucket].info != 0)
		{
			const Bucket pushed = table[_bucket];
			SetBucket(_bucket, _new);
			_new = { NextInfo(pushed.info), pushed.index };
			_bucket = NextBucket(_bucket);
		}
		SetBucket(_bucket, _new);
	}

	template<typename Key, typename Entry, typename EntryKey, typename Hash, typename KeyEqual, typename Allocator>
	inline void HashTable<Key, Entry, EntryKey, Hash, KeyEqual, Allocator>::RemoveBucket(SizeType _bucket)
	{
		const Bucket* table = buckets.Data();
		const SizeType index = table[_bucket].index;
		const SizeType last = entries.Size() - 1;

		// 마지막 원소가 빈 자리로 옮겨 오므로 그 칸의 번호를 먼저 고친다 (칸을 당긴 뒤에는 찾을 수 없다)
		if (index != last)
		{
			const SizeType lastBucket = FindBucketOf(last);
			SetBucket(lastBucket, { table[lastBucket].info, index });
		}

		// 제자리에 있지 않은 칸들을 한 칸씩 당긴다. 삭제 표시가 남지 않아 찾기가 느려지지 않는다
		SizeType next = NextBucket(_bucket);
		while (table[next].info > (DistanceOne | FingerprintMask))
		{
			SetBucket(_bucket, { table[next].info - DistanceOne, table[next].index });
			_bucket = next;
			next = NextBucket(next);
		}
		SetBucket(_bucket, {});

		// Array::RemoveAtSwap은 대입을 쓰는데 맵의 원소는 키를 지키려고 대입을 막아 두었다. 지우고 새로 만든다
		if (index != last)
		{
			Entry* data = entries.Data();
			data[index].~Entry();
			new (&data[index]) Entry(DreamTL::Move(data[last]));
		}
		entries.Pop();
		if constexpr (StoresHash) hashes.RemoveAtSwap(index);
	}
}
