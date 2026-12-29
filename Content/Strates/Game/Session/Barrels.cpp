#include "Barrels.h"

#include <algorithm>

#include <Game/Blocks/HomeBlocks.h>
#include <Game/World/World.h>

namespace Strates::Barrels
{
	using glm::ivec3;
	using glm::vec3;

	const Item* Kind(const Inventory& barrel)
	{
		for (int slot = 0; slot < barrel.Slots(); ++slot) if (!barrel.At(slot).Empty()) return barrel.At(slot).What;
		return nullptr;
	}

	std::string Told(const Inventory& barrel)
	{
		const Item* kind = Kind(barrel);
		return kind ? "Holds " + std::to_string(barrel.CountOf(*kind)) + " " + kind->Name() : "Empty: use it with something in hand to fill it";
	}

	Outcome Use(Inventory& barrel, Inventory& bag, bool much)
	{
		const Item* held = bag.Held().Empty() ? nullptr : bag.Held().What;
		const Item* kind = Kind(barrel);
		if (held && barrel.Takes(*held))
		{
			const int before = barrel.CountOf(*held);
			bag.Hand(bag.Selected(), barrel);
			if (much) for (int slot = 0; slot < bag.Slots(); ++slot) if (bag.At(slot).What == held) bag.Hand(slot, barrel);
			return barrel.CountOf(*held) > before ? Outcome{ true, Told(barrel) } : Outcome{ false, "The barrel is full" };
		}
		if (!kind) return { false, held ? "Only things that pile up go in a barrel" : Told(barrel) };
		const int wanted = std::min(much ? 1 : kind->MaxStack(), barrel.CountOf(*kind));
		const int moved = wanted - bag.Add(*kind, wanted);
		barrel.Take(*kind, moved);
		return moved > 0 ? Outcome{ true, Told(barrel) } : Outcome{ false, "The bag is full" };
	}

	void Build(const World& world, const Stores& stores, const vec3& eye, const ItemModels& models, std::uint16_t plain, std::vector<BodyPart>& out)
	{
		struct Seen { float Far; vec3 Front, Way; const Item* What; float Sky, Lamp; };
		static thread_local std::vector<Seen> seen;
		seen.clear();
		for (const auto& [where, kept] : stores)
		{
			const ivec3 at(where[0], where[1], where[2]);
			if (!kept.OneKind() || glm::length(vec3(at) + 0.5f - eye) > kSeen) continue;
			const Item* what = Kind(kept);
			if (!what || !dynamic_cast<const BarrelBlock*>(&world.BlockAt(at))) continue;
			const ivec3 way = BarrelBlock::Front(world.GetMeta(at));
			const vec3 front = vec3(at) + 0.5f + 0.5f * vec3(way);
			if (glm::dot(eye - front, vec3(way)) <= 0.0f || world.TraitsAt(at + way).HidesNeighbours) continue;   // seen from behind, or walled in
			const std::uint8_t light = world.GetLight(at + way);
			seen.push_back({ glm::length(front - eye), front, vec3(way), what, float(light >> 4) / 15.0f, float(light & 15) / 15.0f });
		}
		std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.Far < b.Far; });

		constexpr float kSize = 0.5f, kFlat = 0.18f;   // of the picture; how much of its thickness is left
		std::size_t used = 0;
		for (const Seen& one : seen)
		{
			const glm::mat3 turn(glm::cross(vec3(0.0f, 1.0f, 0.0f), one.Way), vec3(0.0f, 1.0f, 0.0f), one.Way);
			const std::vector<ItemModel::Piece>& pieces = models.Of(*one.What).Pieces;
			if (pieces.empty()) continue;
			if (used + pieces.size() > kPieces)
			{
				vec3 sum(0.0f);
				float share = 0.0f;
				for (const ItemModel::Piece& piece : pieces) { const vec3 side = piece.High - piece.Low; sum += piece.Color * side.x * side.y; share += side.x * side.y; }
				BodyPart plate;
				plate.Center = one.Front;
				plate.Half = vec3(0.17f, 0.17f, 0.02f);
				plate.Turn = turn;
				plate.Color = pieces[0].Textured ? pieces[0].Color : sum / std::max(share, 0.001f);
				plate.Tile = pieces[0].Textured ? pieces[0].Tile : plain;
				plate.Sky = one.Sky;
				plate.Lamp = one.Lamp;
				out.push_back(plate);
				continue;
			}
			used += pieces.size();
			const std::size_t first = out.size();
			models.Place(*one.What, one.Front, turn, kSize, one.Sky, one.Lamp, out);
			for (std::size_t i = first; i < out.size(); ++i)   // pressed against the wood
			{
				BodyPart& part = out[i];
				part.Center -= one.Way * glm::dot(part.Center - one.Front, one.Way) * (1.0f - kFlat);
				part.Half.z = std::max(part.Half.z * kFlat, 0.012f);
			}
		}
	}
}
