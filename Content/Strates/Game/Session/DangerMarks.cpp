#include "DangerMarks.h"

#include <algorithm>

#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3;
	using glm::vec3;

	void DangerMarks::Show(bool shown)
	{
		m_Shown = shown;
		m_Strip = 0;
		m_Marks.clear();
		m_Next.clear();
	}

	void DangerMarks::Update(const World& world, const Population& creatures, const vec3& player, float night)
	{
		if (!m_Shown) return;
		if (m_Strip == 0) m_Center = BlockAt(player + vec3(0.0f, 0.1f, 0.0f));
		const int x = m_Strip - kAround;
		for (int z = -kAround; z <= kAround; ++z)
		{
			if (x * x + z * z > kAround * kAround) continue;
			for (int y = -kBelow; y <= kAbove; ++y)
			{
				const ivec3 at = m_Center + ivec3(x, y, z);
				if (const Population::Danger what = creatures.DangerAt(world, at, night); what != Population::Danger::None) m_Next.push_back({ at, what });
			}
		}
		if (++m_Strip <= 2 * kAround) return;
		// Shown once it is whole; the closest, if there are too many.
		if (m_Next.size() > kMost)
		{
			const auto far = [&](const Mark& mark) { const ivec3 d = mark.At - m_Center; return d.x * d.x + d.y * d.y + d.z * d.z; };
			std::nth_element(m_Next.begin(), m_Next.begin() + std::ptrdiff_t(kMost), m_Next.end(), [&](const Mark& a, const Mark& b) { return far(a) < far(b); });
			m_Next.resize(kMost);
		}
		m_Marks.swap(m_Next);
		m_Next.clear();
		m_Strip = 0;
	}

	void DangerMarks::Build(std::uint16_t tile, std::vector<BodyPart>& out) const
	{
		for (const Mark& mark : m_Marks)
		{
			BodyPart part;
			part.Center = vec3(mark.At) + vec3(0.5f, 0.02f, 0.5f);
			part.Half = { 0.17f, 0.02f, 0.17f };
			part.Color = mark.What == Population::Danger::Now ? vec3(1.0f, 0.22f, 0.18f) : vec3(1.0f, 0.80f, 0.24f);
			part.Tile = tile;
			part.Glow = 1.0f;
			out.push_back(part);
		}
	}
}
