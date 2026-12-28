#include "Population.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	namespace { constexpr float kNearest = 18.0f, kFarthest = 46.0f, kForgotten = 72.0f; }

	void Population::Update(const World& world, const glm::vec3& player, Vitals* prey, float night, float dt)
	{
		if (Appearing && (m_Wait -= dt) <= 0.0f) { m_Wait = Restless ? 0.1f : 0.3f; TryToAppear(world, player, night); }
		std::vector<std::pair<std::string, glm::vec3>> calls;
		Senses senses{ world, player, prey, night, m_Dice, &calls, Heard, Shoots };
		for (Living& living : m_Living)
			if (living.Who.get() != Ridden && world.IsLoaded(BlockAt(living.Who->GetBody().Position))) 
			{
				living.Who->Update(senses, dt);
				if (living.Who->Smoulder(dt)) Fell(*living.Who);
			}
		for (const auto& [key, at] : calls) if (const CreatureKind* kind = Find(key)) Add(*kind, at);
		Gather(world, player, false);
		std::erase_if(m_Living, [&](const Living& living)
		{
			if (living.Who->IsFriend()) return false;
			const glm::vec3 at = living.Who->GetBody().Position;
			return !living.Who->Alive() || at.y < -8.0f || glm::length(glm::vec2(at.x - player.x, at.z - player.z)) > kForgotten;
		});
	}

	void Population::TryToAppear(const World& world, const glm::vec3& player, float night)
	{
		const auto any = [&]() -> const CreatureKind& { return m_Kinds[std::size_t(m_Dice.Range(0, int(m_Kinds.size()) - 1))]; };
		const CreatureKind* drawn = &any();
		if (world.TraitsAt(BlockAt(player + glm::vec3(0.0f, 1.0f, 0.0f))).Fluid) for (int i = 0; i < 6 && !drawn->Swims; ++i) drawn = &any();   // under water, mostly those that swim
		const CreatureKind& kind = *drawn;
		if (kind.Realm != Realm || CountOf(kind) >= kind.Most + (Restless && kind.Hostile ? 1 : 0) || !m_Dice.Chance(kind.Chance)) return;
		float angle = 0.0f;
		int x = 0, z = 0;
		const auto look = [&](float nearest, float farthest)
		{
			angle = m_Dice.Unit() * 6.2831853f;
			const float far = nearest + m_Dice.Unit() * (farthest - nearest);
			x = int(std::floor(player.x + std::sin(angle) * far));
			z = int(std::floor(player.z + std::cos(angle) * far));
		};
		look(kNearest, kFarthest);
		if (kind.Swims)
		{
			// One sees less far there, and some seas are small.
			for (int i = 0; i < 8; ++i) { look(14.0f, 36.0f); if (world.TraitsAt({ x, kSeaLevel - 2, z }).Fluid) break; }
			int bed = kSeaLevel;
			while (bed > 2 && world.TraitsAt({ x, bed - 1, z }).Fluid) --bed;
			if (bed > kSeaLevel - 2) return;   // hardly any water there
			const int deep = m_Dice.Range(bed, kSeaLevel - 1);
			const glm::vec3 there(float(x) + 0.5f, float(deep), float(z) + 0.5f);
			for (int up = 0; up <= 1; ++up) if (!world.IsLoaded({ x, deep + up, z }) || !world.TraitsAt({ x, deep + up, z }).Fluid) return;
			Body room;
			room.Width = kind.Width;
			room.Height = kind.Height;
			if (std::abs(there.y - player.y) < 24.0f && !room.Overlaps(world, there)) Add(kind, there).Yaw = angle;
			return;
		}
		// From a height near the player's, down to a floor: caves are found as well as hills.
		int y = std::clamp(int(player.y) + m_Dice.Range(-12, 20), 2, kWorldHeight - 4);
		if (!world.IsLoaded({ x, y, z }) || world.TraitsAt({ x, y, z }).Solid) return;
		while (y > 1 && !world.TraitsAt({ x, y - 1, z }).Solid) { if (world.TraitsAt({ x, y - 1, z }).Fluid) return; --y; }
		if (y <= 1) return;   // no ground there
		const std::uint8_t light = world.GetLight({ x, y, z });
		static const std::string nowhere;
		if (!kind.Likes({ CountryAt ? CountryAt(x, z) : nowhere, night, float(light & 15) / 15.0f, float(light >> 4) / 15.0f, Restless })) return;
		Body room;
		room.Width = kind.Width;
		room.Height = kind.Height;
		const glm::vec3 at(float(x) + 0.5f, float(y), float(z) + 0.5f);
		if (!room.Overlaps(world, at)) Add(kind, at).Yaw = angle;
	}

	void Population::Gather(const World& world, const glm::vec3& player, bool all)
	{
		int turn = 0;
		for (const Living& living : m_Living)
		{
			Body& body = living.Who->GetBody();
			if (!living.Who->IsFriend() || living.Who.get() == Ridden) continue;
			if (!all && glm::length(body.Position - player) < 26.0f) continue;
			for (int i = 0; i < 24; ++i)   // the first place with room
			{
				const float angle = float(turn++) * 2.4f, far = i < 12 ? 2.2f : 1.2f;
				const glm::vec3 there = player + glm::vec3(std::sin(angle) * far, 0.1f + 0.5f * float(i % 4), std::cos(angle) * far);
				if (!world.IsLoaded(BlockAt(there)) || body.Overlaps(world, there)) continue;
				body.Position = there;
				body.Velocity = glm::vec3(0.0f);
				break;
			}
		}
	}

	Creature& Population::Add(const CreatureKind& kind, const glm::vec3& at)
	{
		m_Living.push_back({ kind.Make(), &kind });
		m_Living.back().Who->GetBody().Position = at;
		return *m_Living.back().Who;
	}

	Creature* Population::Aimed(const glm::vec3& origin, const glm::vec3& direction, float reach, const Creature* but, bool foes) const
	{
		Creature* best = nullptr;
		for (const Living& living : m_Living)
		{
			if (living.Who.get() == but || (foes && (living.Who->IsFriend() || !living.Who->Alive()))) continue;
			const glm::vec3 inverse = 1.0f / (direction + glm::vec3(1e-6f));
			const glm::vec3 a = (living.Who->GetBody().Low() - 0.1f - origin) * inverse, b = (living.Who->GetBody().High() + 0.1f - origin) * inverse;
			const glm::vec3 low = glm::min(a, b), high = glm::max(a, b);
			const float in = std::max({ low.x, low.y, low.z, 0.0f }), out = std::min({ high.x, high.y, high.z });
			if (in <= out && in < reach) { reach = in; best = living.Who.get(); }
		}
		return best;
	}

	bool Population::Strike(Creature& who, float strength, const glm::vec3& from)
	{
		if (!who.Alive()) return false;   // already down
		who.Strike(strength, from);
		if (who.Alive()) return false;
		Fell(who);
		return true;
	}

	void Population::Fell(Creature& who)
	{
		if (OnFell) OnFell(who.Leaves(m_Dice));
		if (const CreatureKind* kind = KindOf(who); kind && OnDown) OnDown(*kind);
	}

	void Population::StrikeAround(const glm::vec3& center, float wide, float strength, float burn, float chill, const Creature* but)
	{
		for (const Living& living : m_Living)
		{
			Creature& who = *living.Who;
			if (&who == but || !who.Alive() || who.IsFriend() || glm::length(who.GetBody().Position - center) >= wide) continue;
			who.Afflict(burn, chill);
			Strike(who, strength, center);
		}
	}

	void Population::Build(const World& world, const glm::vec3& eye, float reach, std::vector<BodyPart>& out) const
	{
		for (const Living& living : m_Living)
		{
			const Body& body = living.Who->GetBody();
			const std::size_t first = out.size();
			if (glm::length(body.Position - eye) > reach) continue;
			living.Who->Build(out);
			const std::uint8_t light = world.GetLight(BlockAt(body.Position + glm::vec3(0.0f, body.Height * 0.5f, 0.0f)));
			for (std::size_t i = first; i < out.size(); ++i) { out[i].Sky = float(light >> 4) / 15.0f; out[i].Lamp = float(light & 15) / 15.0f; }
		}
	}

	const CreatureKind* Population::Find(std::string_view key) const
	{
		for (const CreatureKind& kind : m_Kinds) if (kind.Key == key) return &kind;
		return nullptr;
	}

	const Creature* Population::Great(const CreatureKind** kind) const
	{
		for (const Living& living : m_Living)
			if (living.Who->Greatness() >= 0.0f)
			{
				if (kind) *kind = living.Kind;
				return living.Who.get();
			}
		return nullptr;
	}

	void Population::Dismiss(const CreatureKind& kind)
	{
		std::erase_if(m_Living, [&](const Living& living) { return living.Kind == &kind; });
	}

	int Population::CountOf(const CreatureKind& kind) const
	{
		return int(std::count_if(m_Living.begin(), m_Living.end(), [&](const Living& living) { return living.Kind == &kind; }));
	}
}
