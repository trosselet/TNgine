#include "Siege.h"

#include <cmath>
#include <vector>

#include <Game/Creatures/Population.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	namespace
	{
		struct Pack { const char* Kind; int Count; bool Rare = false; };
		// To change the raids: here.
		const std::vector<Pack> kPacks[Siege::kWaves] = {
			{ { "frappeur", 4 } },
			{ { "frappeur", 4 }, { "crachesilex", 2 }, { "belier", 1 } },
			{ { "frappeur", 4 }, { "marmitard", 1 }, { "belier", 1 }, { "belier", 1, true } },
		};
	}

	bool Siege::Begin(const ivec3& hearth, const std::string& what)
	{
		if (m_On) return false;
		m_On = true;
		m_At = hearth;
		m_What = what;
		m_Wave = m_Left = 0;
		m_Wait = 4.0f;
		m_Hearth = {};
		m_Hearth.Warding = 0.80f;   // stone, not flesh
		if (Tells) Tells(what == "hearth" ? "A raid is coming. Keep the hearth alight" : "A raid is coming. Keep the " + what + " standing");
		if (Heard) Heard(Sound::Bell, vec3(hearth) + 0.5f);
		return true;
	}

	void Siege::End(Population& creatures)
	{
		m_On = false;
		creatures.Disperse();
	}

	bool Siege::Around(const World& world, float far, float width, float height, vec3& at)
	{
		const float angle = m_Dice.Unit() * 6.2831853f;
		ivec3 cell = m_At + ivec3(int(std::round(std::sin(angle) * far)), 14, int(std::round(std::cos(angle) * far)));
		if (!world.IsLoaded(cell) || world.TraitsAt(cell).Solid) return false;
		while (cell.y > m_At.y - 16 && !world.TraitsAt(cell - ivec3(0, 1, 0)).Solid) { if (world.TraitsAt(cell - ivec3(0, 1, 0)).Fluid) return false; --cell.y; }
		if (cell.y > m_At.y + 6 || cell.y <= m_At.y - 16) return false;   // not from the roofs
		Body room;
		room.Width = width;
		room.Height = height;
		at = vec3(cell) + vec3(0.5f, 0.02f, 0.5f);
		return !room.Overlaps(world, at);
	}

	void Siege::Send(const World& world, Population& creatures)
	{
		++m_Wave;
		m_Since = 0.0f;
		for (const Pack& pack : kPacks[m_Wave - 1])
		{
			const CreatureKind* kind = creatures.Find(pack.Kind);
			for (int i = 0; kind && i < pack.Count; ++i)
				for (int attempt = 0; attempt < 60; ++attempt)
				{
					vec3 at;
					if (!Around(world, attempt < 40 ? 22.0f : 14.0f, kind->Width, kind->Height, at)) continue;
					Creature& who = creatures.Add(*kind, at);
					who.Assails = &m_Hearth;
					who.Goal = vec3(m_At) + vec3(0.5f, 0.0f, 0.5f);
					if (pack.Rare) who.Crown(EliteTraits()[std::size_t(m_Dice.Range(0, int(EliteTraits().size()) - 1))]);
					break;
				}
		}
		if (Tells) Tells("Wave " + std::to_string(m_Wave) + " of " + std::to_string(kWaves));
		if (Heard) Heard(Sound::Bell, vec3(m_At) + 0.5f);
	}

	void Siege::Update(const World& world, Population& creatures, const vec3& player, float dt)
	{
		if (!m_On) return;
		if (glm::length(player - vec3(m_At)) > kLeft) { End(creatures); if (Tells) Tells("You left them to the raid"); return; }
		if (m_Hearth.Fainted()) { End(creatures); if (Tells) Tells(m_What == "hearth" ? "The hearth went dim. They leave with what they came for" : "They had the " + m_What + " down. They leave with what they came for"); return; }
		m_Left = 0;
		creatures.EachOne([&](Creature& who, const CreatureKind&) { m_Left += who.Assails != nullptr && who.Alive(); });
		if (m_Left > 0)
		{
			// Those lost behind a hill are brought nearer.
			if ((m_Since += dt) < 45.0f) return;
			m_Since = 20.0f;
			creatures.EachOne([&](Creature& who, const CreatureKind& kind)
			{
				if (!who.Assails || glm::length(who.GetBody().Position - who.Goal) < 9.0f) return;
				vec3 at;
				for (int attempt = 0; attempt < 30; ++attempt) if (Around(world, 8.0f, kind.Width, kind.Height, at)) { who.GetBody().Position = at; return; }
			});
			return;
		}
		if ((m_Wait -= dt) > 0.0f) return;
		m_Wait = 5.0f;   // to breathe, once this one is down
		if (m_Wave < kWaves) { Send(world, creatures); return; }
		m_On = false;
		if (OnHeld) OnHeld();
	}
}
