#include "Delve.h"

#include <cmath>
#include <vector>

#include <Game/Blocks/DungeonBlocks.h>
#include <Game/Creatures/Population.h>
#include <Game/Items/Item.h>
#include <Game/Player/BlockRay.h>
#include <Game/Player/Player.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3;
	using glm::vec3;

	Delve::Delve(const BlockRegistry& blocks, const ItemRegistry& items) : m_Items(items), m_Spikes(blocks.Find("pointes")), m_Nest(blocks.Find("nid")), m_Door(blocks.Find("porte_scellee")) {}

	void Delve::Update(World& world, Population& creatures, Player& player, float dt)
	{
		m_Now += dt;
		if (player.LastOpened() == Station::Lock) Unlock(world, player);
		if (player.Flying) return;
		Prick(world, player, dt);
		if ((m_Look -= dt) <= 0.0f) { m_Look = 0.05f; Watch(world, creatures, player); }
	}

	void Delve::Prick(World& world, Player& player, float dt)
	{
		m_Sore = std::max(0.0f, m_Sore - dt);
		const vec3 feet = player.GetBody().Position;
		const ivec3 at = BlockAt(feet + vec3(0.0f, 0.03f, 0.0f));
		if (m_Sore > 0.0f || world.GetBlock(at) != m_Spikes || world.GetMeta(at) != SpikeBlock::kOut) return;
		m_Sore = 0.8f;
		player.Health().Blow(feet, 11.0f);
		if (Heard) Heard(Sound::Strike, feet);
	}

	void Delve::Unlock(World& world, Player& player)
	{
		player.TakeOpened();
		const Item* key = m_Items.Find("cle_donjon");
		if (!key || player.Bag().CountOf(*key) == 0) { if (Tells) Tells("It takes a Dungeon Key"); return; }
		player.Bag().Take(*key, 1);
		// The whole door.
		std::vector<ivec3> left{ player.OpenedAt() };
		for (int most = 64; most > 0 && !left.empty(); --most)
		{
			const ivec3 at = left.back();
			left.pop_back();
			if (world.GetBlock(at) != m_Door) continue;
			world.SetBlock(at, kAir);
			for (int face = 0; face < kFaces; ++face) left.push_back(at + FaceNormal(face));
		}
		if (Heard) Heard(Sound::Slam, vec3(player.OpenedAt()) + 0.5f);
		if (Tells) Tells("The door gives way");
	}

	void Delve::Watch(World& world, Population& creatures, const Player& player)
	{
		// One layer at a time: all of them in half a second.
		constexpr int kFar = 8, kUp = 3;
		const vec3 eye = player.Eye();
		m_Layer = (m_Layer + 1) % (2 * kUp + 1);
		const ivec3 here = BlockAt(player.GetBody().Position) + ivec3(0, m_Layer - kUp, 0);
		for (int z = -kFar; z <= kFar; ++z)
			for (int x = -kFar; x <= kFar; ++x)
			{
				const ivec3 at = here + ivec3(x, 0, z);
				if (world.GetBlock(at) != m_Nest) continue;
				if (const auto again = m_Again.find({ at.x, at.y, at.z }); again != m_Again.end() && again->second > m_Now) continue;
				const vec3 toward = vec3(at) + 0.5f - eye;
				const BlockHit seen = CastBlockRay(world, eye, glm::normalize(toward), glm::length(toward) + 1.0f);
				if (!seen.Hit || seen.Block != at) continue;   // not through a wall
				m_Again[{ at.x, at.y, at.z }] = m_Now + 8.0;
				Hatch(world, creatures, at, player.GetBody().Position);
			}
	}

	void Delve::Hatch(World& world, Population& creatures, const ivec3& nest, const vec3& player)
	{
		const bool great = world.GetMeta(nest) == 1;
		const CreatureKind* kind = creatures.Find(great ? "veilleur" : "esquille");
		if (!kind) return;
		int about = 0;
		creatures.EachOne([&](const Creature& who, const CreatureKind& of) { about += &of == kind && !who.IsFriend() && glm::length(who.GetBody().Position - vec3(nest)) < 14.0f; });
		int left = std::min(2, (great ? 2 : 4) - about);
		Body room;
		room.Width = kind->Width;
		room.Height = kind->Height;
		for (int i = 0; i < 40 && left > 0; ++i)
		{
			const float angle = m_Dice.Unit() * 6.2832f, far = 1.4f + 1.6f * m_Dice.Unit();
			const vec3 there = vec3(nest) + vec3(0.5f + std::sin(angle) * far, i % 2 ? -0.98f : 0.02f, 0.5f + std::cos(angle) * far);
			if (room.Overlaps(world, there) || !world.TraitsAt(BlockAt(there - vec3(0.0f, 1.0f, 0.0f))).Solid || glm::length(there - player) < 1.5f) continue;
			creatures.Add(*kind, there);
			--left;
			if (Heard) Heard(Sound::Rise, there);
		}
	}
}
