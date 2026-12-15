#ifndef SCENE_SHADOW_ATLAS_H__INCLUDED
#define SCENE_SHADOW_ATLAS_H__INCLUDED

#include <unordered_map>
#include <vector>

#include <RHI/RHI.h>

namespace TNgine
{
	// Who holds which maps of the spot / point shadow atlas, from frame to frame: a light keeps its
	// maps as long as it needs them and nobody else needs the room, and they are drawn again only
	// when what they show changed (its signature: the light and the casters it reaches).
	class ShadowAtlas
	{
	public:
		struct Result
		{
			int First = -1;        // its first map (-1: no room in one piece)
			bool Redraw = false;
		};

		void Reset(uint32 maps)
		{
			m_Owner.assign(maps, 0);
			m_Entries.clear();
		}
		uint32 GetSize() const { return static_cast<uint32>(m_Owner.size()); }
		void BeginFrame() { ++m_Frame; }

		// id: not 0. count: maps in a row (1 or 6).
		Result Acquire(uint64 id, uint32 count, uint64 signature)
		{
			auto found = m_Entries.find(id);
			if (found != m_Entries.end() && found->second.Count != count)
			{
				Release(found);
				found = m_Entries.end();
			}
			if (found != m_Entries.end())
			{
				Entry& entry = found->second;
				const bool redraw = entry.Signature != signature;
				entry.Signature = signature;
				entry.Used = m_Frame;
				return { entry.First, redraw };
			}
			for (;;)
			{
				const int first = FindRoom(count);
				if (first >= 0)
				{
					for (uint32 i = 0; i < count; ++i) m_Owner[static_cast<size_t>(first) + i] = id;
					m_Entries[id] = { first, count, signature, m_Frame };
					return { first, true };
				}
				// The one nobody asked for the longest makes room.
				auto oldest = m_Entries.end();
				for (auto it = m_Entries.begin(); it != m_Entries.end(); ++it)
				{
					if (it->second.Used != m_Frame && (oldest == m_Entries.end() || it->second.Used < oldest->second.Used)) oldest = it;
				}
				if (oldest == m_Entries.end()) return {};
				Release(oldest);
			}
		}

	private:
		struct Entry { int First = 0; uint32 Count = 0; uint64 Signature = 0; uint64 Used = 0; };

		int FindRoom(uint32 count) const
		{
			uint32 run = 0;
			for (size_t i = 0; i < m_Owner.size(); ++i)
			{
				run = m_Owner[i] == 0 ? run + 1 : 0;
				if (run == count) return static_cast<int>(i + 1 - count);
			}
			return -1;
		}
		void Release(std::unordered_map<uint64, Entry>::iterator it)
		{
			for (uint32 i = 0; i < it->second.Count; ++i) m_Owner[static_cast<size_t>(it->second.First) + i] = 0;
			m_Entries.erase(it);
		}

		std::vector<uint64> m_Owner;   // per map (0: free)
		std::unordered_map<uint64, Entry> m_Entries;
		uint64 m_Frame = 0;
	};
}

#endif // !SCENE_SHADOW_ATLAS_H__INCLUDED
