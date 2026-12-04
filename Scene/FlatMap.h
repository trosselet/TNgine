#ifndef SCENE_FLAT_MAP_H__INCLUDED
#define SCENE_FLAT_MAP_H__INCLUDED

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace TNgine
{
	// A hash map in one array (open addressing, linear probing) for data rebuilt often, like the
	// physics' contacts every step: clear() keeps the memory, so a map refilled each step stops
	// allocating once it has grown, instead of one heap node per entry (std::unordered_map).
	// No erase: entries are only added, then the whole map is cleared.
	template<typename K, typename V, typename Hash = std::hash<K>>
	class FlatMap
	{
	public:
		using value_type = std::pair<K, V>;

		class iterator
		{
		public:
			iterator(FlatMap* map, size_t index) : m_Map(map), m_Index(index) { Skip(); }
			value_type& operator*() const { return m_Map->m_Slots[m_Index]; }
			value_type* operator->() const { return &m_Map->m_Slots[m_Index]; }
			iterator& operator++() { ++m_Index; Skip(); return *this; }
			bool operator==(const iterator& o) const { return m_Index == o.m_Index; }
			bool operator!=(const iterator& o) const { return m_Index != o.m_Index; }
		private:
			void Skip() { while (m_Index < m_Map->m_Used.size() && !m_Map->m_Used[m_Index]) ++m_Index; }
			FlatMap* m_Map;
			size_t m_Index;
		};
		class const_iterator
		{
		public:
			const_iterator(const FlatMap* map, size_t index) : m_Map(map), m_Index(index) { Skip(); }
			const value_type& operator*() const { return m_Map->m_Slots[m_Index]; }
			const value_type* operator->() const { return &m_Map->m_Slots[m_Index]; }
			const_iterator& operator++() { ++m_Index; Skip(); return *this; }
			bool operator==(const const_iterator& o) const { return m_Index == o.m_Index; }
			bool operator!=(const const_iterator& o) const { return m_Index != o.m_Index; }
		private:
			void Skip() { while (m_Index < m_Map->m_Used.size() && !m_Map->m_Used[m_Index]) ++m_Index; }
			const FlatMap* m_Map;
			size_t m_Index;
		};

		iterator begin() { return iterator(this, 0); }
		iterator end() { return iterator(this, m_Used.size()); }
		const_iterator begin() const { return const_iterator(this, 0); }
		const_iterator end() const { return const_iterator(this, m_Used.size()); }

		size_t size() const { return m_Count; }
		bool empty() const { return m_Count == 0; }

		void clear()
		{
			if (m_Count == 0) return;
			for (size_t i = 0; i < m_Used.size(); ++i)
			{
				if (m_Used[i]) { m_Used[i] = 0; m_Slots[i] = value_type(); }
			}
			m_Count = 0;
		}

		void reserve(size_t count)
		{
			size_t capacity = 16;
			while (capacity < count * 2) capacity *= 2;
			if (capacity > m_Used.size()) Rehash(capacity);
		}

		iterator find(const K& key)
		{
			const size_t i = Find(key);
			return i == npos ? end() : iterator(this, i);
		}
		const_iterator find(const K& key) const
		{
			const size_t i = Find(key);
			return i == npos ? end() : const_iterator(this, i);
		}
		size_t count(const K& key) const { return Find(key) == npos ? 0 : 1; }

		template<typename... Args>
		std::pair<iterator, bool> try_emplace(const K& key, Args&&... args)
		{
			if ((m_Count + 1) * 2 > m_Used.size()) Rehash(m_Used.empty() ? 16 : m_Used.size() * 2);
			size_t i = Hash()(key) & (m_Used.size() - 1);
			while (m_Used[i])
			{
				if (m_Slots[i].first == key) return { iterator(this, i), false };
				i = (i + 1) & (m_Used.size() - 1);
			}
			m_Used[i] = 1;
			m_Slots[i] = value_type(key, V(std::forward<Args>(args)...));
			++m_Count;
			return { iterator(this, i), true };
		}

		V& operator[](const K& key) { return try_emplace(key).first->second; }

	private:
		static constexpr size_t npos = static_cast<size_t>(-1);

		size_t Find(const K& key) const
		{
			if (m_Count == 0) return npos;
			size_t i = Hash()(key) & (m_Used.size() - 1);
			while (m_Used[i])
			{
				if (m_Slots[i].first == key) return i;
				i = (i + 1) & (m_Used.size() - 1);
			}
			return npos;
		}

		void Rehash(size_t capacity)
		{
			std::vector<value_type> slots(capacity);
			std::vector<unsigned char> used(capacity, 0);
			for (size_t i = 0; i < m_Used.size(); ++i)
			{
				if (!m_Used[i]) continue;
				size_t j = Hash()(m_Slots[i].first) & (capacity - 1);
				while (used[j]) j = (j + 1) & (capacity - 1);
				used[j] = 1;
				slots[j] = std::move(m_Slots[i]);
			}
			m_Slots.swap(slots);
			m_Used.swap(used);
		}

		std::vector<value_type> m_Slots;
		std::vector<unsigned char> m_Used;
		size_t m_Count = 0;
	};
}

#endif // !SCENE_FLAT_MAP_H__INCLUDED
