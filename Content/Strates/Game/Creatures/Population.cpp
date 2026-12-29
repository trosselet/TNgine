#include "Population.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>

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
			if (living.Who.get() != Ridden && !Elsewhere(living) && world.IsLoaded(BlockAt(living.Who->GetBody().Position)))
			{
				Creature* foe = living.Who->IsFriend() || living.Who->Guards() > 0.0f ? FoeOf(*living.Who, player) : nullptr;
				senses.Foe = foe;
				senses.Bites = false;
				if (living.Who->Assails) Raid(living, senses, dt);
				else Act(living, senses, dt);
				if (senses.Bites && foe) Bite(*living.Who, *living.Kind, *foe);
				if (living.Who->Smoulder(dt)) Fell(*living.Who);
			}
		for (const auto& [kind, at] : std::exchange(m_Born, {})) Add(*kind, at);
		for (const auto& [key, at] : calls) if (const CreatureKind* kind = Find(key)) Add(*kind, at);
		Gather(world, player, false);
		if (std::none_of(m_Living.begin(), m_Living.end(), [&](const Living& living) { return living.Who.get() == m_Marked && living.Who->Alive(); })) m_Marked = nullptr;
		std::erase_if(m_Living, [&](const Living& living)
		{
			if (living.Who->IsFriend()) return false;
			const glm::vec3 at = living.Who->GetBody().Position;
			if (living.Who->Kept) return !living.Who->Alive();
			return !living.Who->Alive() || at.y < -8.0f || glm::length(glm::vec2(at.x - player.x, at.z - player.z)) > kForgotten;
		});
	}

	void Population::Raid(Living& living, Senses& senses, float dt)
	{
		Creature& who = *living.Who;
		const auto shoots = senses.Shoots;
		const glm::vec3 player = senses.Player;
		Vitals* prey = senses.Prey;
		const float night = senses.Night;
		senses.Night = 1.0f;   // the morning does not stop them
		if (!prey || glm::length(player - who.GetBody().Position) > 8.0f)
		{
			senses.Player = who.Goal;
			senses.Prey = who.Assails;
			if (shoots) senses.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { who.Assails->Blow(from, 0.5f * shot.Harm); shoots(from, velocity, shot); };
		}
		Act(living, senses, dt);
		senses.Shoots = shoots;
		senses.Player = player;
		senses.Prey = prey;
		senses.Night = night;
	}

	void Population::Act(Living& living, Senses& senses, float dt)
	{
		Creature& who = *living.Who;
		const EliteTrait* trait = who.IsFriend() ? nullptr : who.Elite();
		if (!trait) { who.Update(senses, dt); return; }
		Vitals* prey = senses.Prey;
		const float before = prey ? prey->Vigour() : 0.0f;
		const auto shoots = senses.Shoots;
		if (shoots) senses.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { Shot harder = shot; harder.Harm *= trait->Harm; harder.Color = trait->Color; shoots(from, velocity, harder); };
		if (prey) prey->Fierce = trait->Harm;
		who.Update(senses, dt);
		senses.Shoots = shoots;
		if (!prey) return;
		prey->Fierce = 1.0f;
		if (prey->Vigour() >= before) return;
		prey->Chill(trait->Chills);
		who.Drink(trait->Drinks);
	}

	const Creature* Population::Elite(const glm::vec3& from, float reach, const CreatureKind** kind) const
	{
		const Creature* best = nullptr;
		for (const Living& living : m_Living)
			if (const float far = glm::length(living.Who->GetBody().Position - from); living.Who->Elite() && living.Who->Alive() && far < reach)
			{
				reach = far;
				best = living.Who.get();
				if (kind) *kind = living.Kind;
			}
		return best;
	}

	Place Population::PlaceAt(const World& world, const glm::ivec3& at, float night) const
	{
		static const std::string nowhere;
		const std::uint8_t light = world.GetLight(at);
		return { CountryAt ? CountryAt(at.x, at.z) : nowhere, night, float(light & 15) / 15.0f, float(light >> 4) / 15.0f, Restless, float(at.y), world.BlockAt(at - glm::ivec3(0, 1, 0)).Key() };
	}

	Population::Danger Population::DangerAt(const World& world, const glm::ivec3& at, float night) const
	{
		if (at.y < 2 || !world.IsLoaded(at) || world.TraitsAt(at).Solid || world.TraitsAt(at).Fluid || !world.TraitsAt(at - glm::ivec3(0, 1, 0)).Solid) return Danger::None;
		if (Guarded && Guarded(at)) return Danger::None;
		const Place now = PlaceAt(world, at, night), dark = PlaceAt(world, at, 1.0f);
		Danger worst = Danger::None;
		for (const CreatureKind& kind : m_Kinds)
		{
			if (!kind.Hostile || kind.Swims || kind.Realm != Realm || kind.Most == 0 || !kind.Bell.empty()) continue;
			const bool today = kind.Likes(now);
			if (!today && (worst == Danger::Night || !kind.Likes(dark))) continue;
			Body room;
			room.Width = kind.Width;
			room.Height = kind.Height;
			if (room.Overlaps(world, glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f))) continue;
			if (today) return Danger::Now;
			worst = Danger::Night;
		}
		return worst;
	}

	void Population::TryToAppear(const World& world, const glm::vec3& player, float night)
	{
		const auto any = [&]() -> const CreatureKind& { return m_Kinds[std::size_t(m_Dice.Range(0, int(m_Kinds.size()) - 1))]; };
		const CreatureKind* drawn = &any();
		// Of this world, and of those that come by themselves: else each new kind would make all the others rarer.
		for (int i = 0; i < 8 && (drawn->Realm != Realm || drawn->Most == 0 || !drawn->Bell.empty()); ++i) drawn = &any();
		if (world.TraitsAt(BlockAt(player + glm::vec3(0.0f, 1.0f, 0.0f))).Fluid) for (int i = 0; i < 6 && !drawn->Swims; ++i) drawn = &any();   // under water, mostly those that swim
		const auto wanted = [&](const CreatureKind& kind) { return kind.Realm == Realm && CountOf(kind) < (Gentle && kind.Hostile ? 1 : kind.Most + (Restless && kind.Hostile ? 1 : 0)) && m_Dice.Chance(kind.Chance); };
		if (drawn->Swims && !wanted(*drawn)) return;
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
		if (drawn->Swims)
		{
			const CreatureKind& kind = *drawn;
			// One sees less far there, and some seas are small.
			for (int i = 0; i < 8; ++i) { look(14.0f, 36.0f); if (world.TraitsAt({ x, kSeaLevel - 2, z }).Fluid) break; }
			int bed = kSeaLevel;
			while (bed > 2 && world.TraitsAt({ x, bed - 1, z }).Fluid) --bed;
			if (bed > kSeaLevel - 2) return;   // hardly any water there
			const int deep = m_Dice.Range(bed, kSeaLevel - 1);
			if (kind.Hostile && Guarded && Guarded({ x, deep, z })) return;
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
		const std::string& ground = world.BlockAt({ x, y - 1, z }).Key();
		// Where some are at home, they come before the others: such places are small, and one soon leaves them.
		for (const CreatureKind& own : m_Kinds) if (!own.Dwells.empty() && own.Dwells == ground && m_Dice.Chance(0.5f)) drawn = &own;
		const CreatureKind& kind = *drawn;
		if (!wanted(kind)) return;
		if (kind.Hostile && Guarded && Guarded({ x, y, z })) return;
		if (!kind.Likes(PlaceAt(world, { x, y, z }, night))) return;
		Body room;
		room.Width = kind.Width;
		room.Height = kind.Height;
		const glm::vec3 at(float(x) + 0.5f, float(y), float(z) + 0.5f);
		if (room.Overlaps(world, at)) return;
		Creature& who = Add(kind, at);
		who.Yaw = angle;
		// Now and then a rare one, one at a time.
		if (kind.Hostile && who.Greatness() < 0.0f && !Elite(player, kForgotten) && m_Dice.Chance(Restless ? 2.0f * Rare : Rare))
			who.Crown(EliteTraits()[std::size_t(m_Dice.Range(0, int(EliteTraits().size()) - 1))]);
	}

	void Population::Gather(const World& world, const glm::vec3& player, bool all)
	{
		int turn = 0;
		for (const Living& living : m_Living)
		{
			Body& body = living.Who->GetBody();
			if (!living.Who->IsFriend() || living.Who.get() == Ridden || living.Who->Tie.Posted()) continue;
			if (!all && glm::length(body.Position - player) < 26.0f) continue;
			for (int i = 0; i < 24; ++i)   // the first place with room
			{
				const float angle = float(turn++) * 2.4f, far = i < 12 ? 2.2f : 1.2f;
				const glm::vec3 there = player + glm::vec3(std::sin(angle) * far, 0.1f + 0.5f * float(i % 4), std::cos(angle) * far);
				if (!world.IsLoaded(BlockAt(there)) || body.Overlaps(world, there)) continue;
				if (living.Who->Swims() && !(world.TraitsAt(BlockAt(there)).Fluid && world.TraitsAt(BlockAt(there + glm::vec3(0.0f, body.Height, 0.0f))).Fluid)) continue;   // it waits for who dives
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

	Creature* Population::Striker(const glm::vec3& from)
	{
		Creature* best = nullptr;
		float nearest = 1.8f;
		for (const Living& living : m_Living)
			if (const float far = glm::length(living.Who->GetBody().Position - from); far < nearest && living.Who->Alive() && !living.Who->IsFriend()) { nearest = far; best = living.Who.get(); }
		return best;
	}

	Creature* Population::Daze(const glm::vec3& from, const glm::vec3& by, float seconds)
	{
		Creature* best = Striker(from);
		if (best) best->Daze(by, seconds);
		return best;
	}

	Creature* Population::Aimed(const glm::vec3& origin, const glm::vec3& direction, float reach, const Creature* but, bool foes) const
	{
		Creature* best = nullptr;
		for (const Living& living : m_Living)
		{
			if (living.Who.get() == but || Elsewhere(living) || (foes && (living.Who->IsFriend() || !living.Who->Alive()))) continue;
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
		const EliteTrait* trait = who.Elite();
		if (OnFell) for (int i = 0; i < (trait ? 3 : 1); ++i) OnFell(who.Leaves(m_Dice));
		if (const CreatureKind* kind = KindOf(who); trait && kind)
		{
			if (OnFell) OnFell({ "noyau_elite", 1 });
			if (OnFell && m_Dice.Chance(0.30f)) OnFell({ trait->Relic, 1 });
			if (OnElite) OnElite(*trait, *kind);
			for (int i = 0; i < trait->Splits; ++i) m_Born.push_back({ kind, who.GetBody().Position + glm::vec3(0.0f, 0.1f + 0.2f * float(i), 0.0f) });
		}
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
			if (glm::length(body.Position - eye) > reach || Elsewhere(living)) continue;
			if (glm::all(glm::greaterThan(eye, body.Low() - 0.2f)) && glm::all(glm::lessThan(eye, body.High() + 0.2f))) continue;   // one would see it from inside
			living.Who->Build(out);
			const EliteTrait* trait = living.Who->IsFriend() ? nullptr : living.Who->Elite();
			if (const float size = (0.45f + 0.55f * living.Who->Growth) * (trait ? trait->Size : 1.0f); size != 1.0f)
				for (std::size_t i = first; i < out.size(); ++i) { out[i].Center = body.Position + (out[i].Center - body.Position) * size; out[i].Half *= size; }
			for (int i = 0; trait && i < 3; ++i)   // three gems turn over a rare one
			{
				const float turn = living.Who->Age() * 1.8f + 2.0944f * float(i);
				BodyPart gem;
				gem.Center = body.Position + glm::vec3(0.34f * std::sin(turn), body.Height * trait->Size + 0.40f, 0.34f * std::cos(turn));
				gem.Half = glm::vec3(0.035f, 0.065f, 0.035f);
				gem.Turn = glm::mat3(glm::rotate(glm::mat4(1.0f), turn, glm::vec3(0, 1, 0)));
				gem.Color = trait->Color;
				gem.Tile = Sign;
				gem.Glow = 1.0f;
				out.push_back(gem);
			}
			if (living.Who->IsFriend() && living.Who.get() != Ridden)   // a sign of what it was told, larger with its collar
			{
				static const glm::vec3 colors[] = { { 0.50f, 0.95f, 0.70f }, { 0.55f, 0.75f, 1.0f }, { 1.0f, 0.72f, 0.36f } };
				BodyPart sign;
				sign.Center = body.Position + glm::vec3(0.0f, body.Height + 0.45f, 0.0f);
				sign.Half = glm::vec3(0.05f + 0.015f * float(living.Who->Tie.Collar));
				sign.Turn = glm::mat3(glm::rotate(glm::rotate(glm::mat4(1.0f), living.Who->Yaw, glm::vec3(0, 1, 0)), 0.785f, glm::vec3(0, 0, 1)));
				sign.Color = colors[std::size_t(living.Who->Tie.Does)];
				sign.Tile = Sign;
				sign.Glow = 0.9f;
				out.push_back(sign);
			}
			const std::uint8_t light = world.GetLight(BlockAt(body.Position + glm::vec3(0.0f, body.Height * 0.5f, 0.0f)));
			for (std::size_t i = first; i < out.size(); ++i) { out[i].Sky = float(light >> 4) / 15.0f; out[i].Lamp = float(light & 15) / 15.0f; }
		}
	}

	Creature* Population::FoeOf(const Creature& friendly, const glm::vec3& player) const
	{
		if (friendly.Tie.Does == Bond::Order::Wait) return nullptr;
		const bool guard = friendly.Guards() > 0.0f;
		const glm::vec3 around = guard ? friendly.Home : friendly.Tie.Posted() ? friendly.Tie.Post : player;
		const float keeps = guard ? 15.0f : 10.0f;
		Creature* best = nullptr;
		float nearest = keeps;   // from where it has to be: it does not go off
		if (m_Marked && glm::length(m_Marked->GetBody().Position - around) < 16.0f) nearest = 16.0f;   // that one runs away
		for (const Living& living : m_Living)
		{
			Creature& who = *living.Who;
			if (who.IsFriend() || !who.Alive() || who.House >= 0) continue;
			if (who.GetBody().InFluid() != friendly.Swims()) continue;   // each fights where it lives
			if (!living.Kind->Hostile && !who.Bound && who.Greatness() < 0.0f && &who != m_Marked) continue;
			const glm::vec3 gap = who.GetBody().Position - around;
			if (const float far = glm::length(gap); far < (&who == m_Marked ? nearest : std::min(nearest, keeps)) && std::abs(who.GetBody().Position.y - friendly.GetBody().Position.y) < 4.0f) { nearest = far; best = &who; }
		}
		return best;
	}

	void Population::Bite(Creature& friendly, const CreatureKind& kind, Creature& foe)
	{
		if (friendly.Guards() > 0.0f)
		{
			if (Heard) Heard(Sound::Strike, foe.GetBody().Position);
			Strike(foe, friendly.Guards(), friendly.GetBody().Position);
			return;
		}
		const int rank = friendly.Tie.Rank();
		Mark(foe);   // it is not let go
		if (Heard) Heard(Sound::Strike, foe.GetBody().Position);
		const bool fell = Strike(foe, friendly.Tie.Bite(), friendly.GetBody().Position);
		friendly.Tie.Deeds += fell ? 4 : 1;
		if (friendly.Tie.Rank() > rank && OnRank) OnRank(friendly, kind);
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

	void Population::Disperse()
	{
		std::erase_if(m_Living, [](const Living& living) { return living.Who->Assails != nullptr; });
	}

	int Population::CountOf(const CreatureKind& kind) const
	{
		return int(std::count_if(m_Living.begin(), m_Living.end(), [&](const Living& living) { return living.Kind == &kind && !living.Who->Kept; }));
	}
}
