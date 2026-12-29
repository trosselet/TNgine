#include "Freight.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <Game/Base/Noise.h>
#include <Game/Blocks/WetBlocks.h>
#include <Game/World/World.h>

#include "StorageNetwork.h"

namespace Strates
{
	using glm::ivec3, glm::vec3;

	namespace
	{
		const ivec3 kUp(0, 1, 0);
		bool Works(const Block& block) { return dynamic_cast<const PullerBlock*>(&block) || dynamic_cast<const LiftBlock*>(&block) || dynamic_cast<const HarvesterBlock*>(&block) || dynamic_cast<const CrafterBlock*>(&block) || dynamic_cast<const FishTrapBlock*>(&block); }
	}

	const ConveyorBlock* Freight::ConveyorAt(const World& world, const ivec3& at) { return dynamic_cast<const ConveyorBlock*>(&world.BlockAt(at)); }

	void Freight::Notice(const ivec3& at, const Block& block)
	{
		if (!m_Orders.empty() && !dynamic_cast<const CrafterBlock*>(&block)) m_Orders.erase(at);
		if (Works(block)) m_Machines.insert(at);
		else if (!m_Machines.empty()) m_Machines.erase(at);
	}

	bool Freight::Load(const World& world, const ivec3& at, const ItemStack& stack)
	{
		if (stack.Empty() || !ConveyorAt(world, at) || m_Goods.contains(at) || m_Goods.size() >= kMost) return false;
		m_Goods[at] = { stack, 0.5f, vec3(at) + vec3(0.5f, 1.0f, 0.5f) };
		return true;
	}

	ItemStack Freight::TakeAt(const ivec3& at)
	{
		const auto found = m_Goods.find(at);
		if (found == m_Goods.end()) return {};
		const ItemStack what = found->second.What;
		m_Goods.erase(found);
		return what;
	}

	bool Freight::HandTo(const World& world, const ivec3& to, const ivec3& way, const Good& good, const vec3& from)
	{
		if (Inventory* chest = ChestAt ? ChestAt(to) : nullptr) return chest->Put(good.What);
		if (IsStore && IsStore(to)) return Store(to, good.What);
		if (!ConveyorAt(world, to) || DirectedMachine::Way(world.GetMeta(to)) == -way || m_Goods.contains(to)) return false;
		m_Goods[to] = { good.What, 0.0f, from };
		return true;
	}

	bool Freight::Advance(const World& world, const ivec3& at, const ConveyorBlock& belt, const Good& good)
	{
		const std::uint8_t meta = world.GetMeta(at);
		const ivec3 way = DirectedMachine::Way(meta), next = at + way, aside(way.z, 0, way.x);
		if (!world.IsLoaded(next)) return false;
		if (belt.Sorts() && ChestAt)
			for (const ivec3& side : { at + aside, at - aside })
				if (Inventory* chest = ChestAt(side); chest && chest->CountOf(*good.What.What) > 0 && chest->Put(good.What)) return true;
		const vec3 from = Exit(at, meta);
		if (Takes(world, next)) return HandTo(world, next, way, good, from);
		if (!world.TraitsAt(next).Solid && HandTo(world, next - kUp, way, good, from)) return true;   // one step down
		return ConveyorAt(world, next + kUp) && !world.TraitsAt(at + kUp).Solid && HandTo(world, next + kUp, way, good, from);   // or up
	}

	void Freight::Update(World& world, float dt)
	{
		for (auto it = m_Goods.begin(); it != m_Goods.end();)
		{
			const ivec3 at = it->first;
			if (!world.IsLoaded(at)) { ++it; continue; }
			const ConveyorBlock* belt = ConveyorAt(world, at);
			if (!belt)
			{
				const ItemStack what = it->second.What;
				it = m_Goods.erase(it);
				if (OnFreed) OnFreed(what);
				continue;
			}
			if (MachineBlock::Stopped(world, at)) { ++it; continue; }
			it->second.Way = std::min(1.0f, it->second.Way + kSpeed * dt);
			if (it->second.Way >= 1.0f && Advance(world, at, *belt, it->second)) it = m_Goods.erase(it);
			else ++it;
		}
		const bool slow = (m_NextWork -= dt) <= 0.0f;
		if (slow) m_NextWork = kWorkEvery;
		if (const bool pull = (m_NextPull -= dt) <= 0.0f; pull || slow)
		{
			if (pull) m_NextPull = kPullEvery;
			Work(world, pull, slow);
		}
	}

	void Freight::Work(World& world, bool pull, bool slow)
	{
		std::erase_if(m_Machines, [&](const ivec3& at) { return world.IsLoaded(at) && !Works(world.BlockAt(at)); });
		const std::vector<ivec3> all(m_Machines.begin(), m_Machines.end());   // sowing tells the world, that tells us
		for (const ivec3& at : all)
		{
			if (!world.IsLoaded(at)) continue;
			const Block& block = world.BlockAt(at);
			if (dynamic_cast<const LiftBlock*>(&block) || MachineBlock::Stopped(world, at)) continue;
			if (dynamic_cast<const PullerBlock*>(&block)) { if (pull) Pull(world, at); }
			else if (!slow) continue;
			else if (dynamic_cast<const HarvesterBlock*>(&block)) Harvest(world, at);
			else if (dynamic_cast<const FishTrapBlock*>(&block)) Fish(world, at);
			else Craft(world, at);
		}
	}

	void Freight::Pull(const World& world, const ivec3& at)
	{
		const std::uint8_t meta = world.GetMeta(at);
		const ivec3 way = DirectedMachine::Way(meta);
		Inventory* chest = ChestAt ? ChestAt(at - way) : nullptr;
		if (!chest || chest->IsEmpty() || m_Goods.size() >= kMost || !world.IsLoaded(at + way)) return;
		for (int slot = 0; slot < Inventory::kSlots; ++slot)
		{
			ItemStack one = chest->At(slot);
			if (one.Empty()) continue;
			one.Count = 1;
			if (HandTo(world, at + way, way, { one, 0.0f, {} }, Exit(at, meta))) { chest->TakeOne(slot); break; }
			if (!ChestAt(at + way)) break;   // a conveyor that is busy is so for all of them
		}
	}

	void Freight::Harvest(World& world, const ivec3& at)
	{
		if (!Known || m_Goods.size() >= kMost) return;
		for (int y = -1; y <= 1; ++y)
			for (int z = -HarvesterBlock::kReach; z <= HarvesterBlock::kReach; ++z)
				for (int x = -HarvesterBlock::kReach; x <= HarvesterBlock::kReach; ++x)
				{
					const ivec3 there = at + ivec3(x, y, z);
					if (!world.IsLoaded(there)) continue;
					const std::uint8_t meta = world.GetMeta(there);
					const auto* crop = dynamic_cast<const CropBlock*>(&world.BlockAt(there));
					if (!crop || meta < CropBlock::kRipe) continue;
					// The seeds are for the next time.
					ItemStack what;
					Random dice(1);
					for (const Drop& drop : crop->Leaves({ world, there, meta }, dice)) if (drop.Item != crop->Key()) what = { Known(drop.Item), drop.Count };
					if (what.Empty()) continue;
					for (std::uint8_t side = 0; side < 4; ++side)
						if (const ivec3 way = WayOf(side); world.IsLoaded(at + way) && HandTo(world, at + way, way, { what, 0.0f, {} }, Exit(at, side))) { world.SetBlock(there, crop->Id(), 0); return; }
					return;   // nowhere to put it: it waits
				}
	}

	void Freight::Fish(const World& world, const ivec3& at)
	{
		Inventory* basket = ChestAt && CatchAt && Known ? ChestAt(at) : nullptr;
		if (!basket) return;
		int held = 0, sharing = 0;
		for (int slot = 0; slot < basket->Slots(); ++slot) held += basket->At(slot).Count;
		if (held >= FishTrapBlock::kHolds || !FishTrapBlock::HasRoom(world, at)) return;
		for (const ivec3& other : m_Machines)
			if (const ivec3 far = glm::abs(other - at); std::max({ far.x, far.y, far.z }) < FishTrapBlock::kApart && dynamic_cast<const FishTrapBlock*>(&world.BlockAt(other))) ++sharing;
		if (!m_Dice.Chance(kWorkEvery / (FishTrapBlock::kEvery * float(std::max(sharing, 1))))) return;
		if (const Item* what = Known(CatchAt(at, m_Dice))) basket->Add(*what, 1);
	}

	bool Freight::Order(const ivec3& at, const Item& what)
	{
		if (!Book || std::none_of(Book->All().begin(), Book->All().end(), [&](const Recipe& recipe) { return recipe.Result == &what && recipe.Where != Station::Trade; })) return false;
		m_Orders[at] = &what;
		return true;
	}

	const Item* Freight::OrderAt(const ivec3& at) const
	{
		const auto order = m_Orders.find(at);
		return order != m_Orders.end() ? order->second : nullptr;
	}

	void Freight::Craft(const World& world, const ivec3& at)
	{
		const std::uint8_t meta = world.GetMeta(at);
		const ivec3 way = DirectedMachine::Way(meta);
		const Item* what = OrderAt(at);
		Inventory* chest = what && Book && ChestAt ? ChestAt(at - way) : nullptr;
		if (!chest || m_Goods.size() >= kMost || !world.IsLoaded(at + way)) return;
		const auto beside = [&](Station station)
		{
			if (station == Station::Hand || station == Station::Press) return true;
			for (int face = 0; face < kFaces; ++face) if (world.BlockAt(at + FaceNormal(face)).GetStation() == station) return true;
			return false;
		};
		for (const Recipe& recipe : Book->All())
		{
			if (recipe.Result != what || recipe.Where == Station::Trade || !beside(recipe.Where) || !RecipeBook::CanMake(recipe, *chest)) continue;
			if (!HandTo(world, at + way, way, { { what, recipe.Count }, 0.0f, {} }, Exit(at, meta))) return;
			for (const Layer& layer : recipe.Pile) chest->Take(*layer.What, layer.Count);
			return;
		}
	}

	bool Freight::Carry(const World& world, Body& body, bool sinks, float dt)
	{
		const ivec3 under = BlockAt(body.Position - vec3(0.0f, 0.05f, 0.0f));
		if (body.OnGround() && ConveyorAt(world, under))
		{
			if (!MachineBlock::Stopped(world, under)) body.Carry(world, vec3(DirectedMachine::Way(world.GetMeta(under))) * kSpeed * dt);
			return false;
		}
		// Down to the first thing in the way: is it a lift?
		ivec3 at = under;
		for (int down = 0; down < LiftBlock::kHigh && at.y > 0 && !world.TraitsAt(at).Solid; ++down) --at.y;
		if (!dynamic_cast<const LiftBlock*>(&world.BlockAt(at)) || MachineBlock::Stopped(world, at)) return false;
		const float left = float(at.y + LiftBlock::kHigh) - body.Position.y;
		// Its weight takes 3 of it.
		const float wanted = sinks ? -2.0f : std::clamp(3.0f + left * 3.0f, 0.0f, 9.0f);
		body.Velocity.y = wanted + (body.Velocity.y - wanted) * std::exp(-9.0f * dt);
		if (!sinks) body.Velocity.y = std::max(body.Velocity.y, std::min(wanted, 1.0f));   // off the ground at once
		return true;
	}

	const Freight::Look& Freight::LookOf(const Item& item, const TileSet& tiles, std::uint16_t plain) const
	{
		const auto [known, added] = m_Looks.try_emplace(&item);
		if (added)
		{
			vec3 sum(0.0f);
			float count = 0.0f;
			for (const Pixel& pixel : item.Picture(tiles, 12))
				if (pixel.A > 127) { const vec3 color = vec3(pixel.R, pixel.G, pixel.B) / 255.0f; sum += color; ++count; }
			known->second = { plain, count > 0.0f ? glm::min(sum / count * 1.35f, vec3(1.0f)) : vec3(1.0f) };
		}
		return known->second;
	}

	void Freight::Build(const World& world, const vec3& eye, const TileSet& tiles, std::uint16_t plain, float time, std::vector<BodyPart>& out) const
	{
		const auto lit = [&](BodyPart part)
		{
			const std::uint8_t light = world.GetLight(BlockAt(part.Center));
			part.Sky = float(light >> 4) / 15.0f;
			part.Lamp = float(light & 15) / 15.0f;
			out.push_back(part);
		};
		for (const auto& [at, good] : m_Goods)
		{
			if (glm::length(vec3(at) - eye) > 40.0f || !ConveyorAt(world, at)) continue;
			const vec3 middle = vec3(at) + vec3(0.5f, 1.0f, 0.5f), exit = Exit(at, world.GetMeta(at));
			const Look& look = LookOf(*good.What.What, tiles, plain);
			BodyPart part;
			part.Half = vec3(0.17f, 0.17f, 0.17f);
			part.Center = (good.Way < 0.5f ? glm::mix(good.From, middle, good.Way * 2.0f) : glm::mix(middle, exit, good.Way * 2.0f - 1.0f)) + vec3(0.0f, 0.18f, 0.0f);
			part.Tile = look.Tile;
			part.Color = look.Color;
			part.Glow = 0.3f;
			lit(part);
		}
		for (const ivec3& at : m_Machines)
		{
			if (glm::length(vec3(at) - eye) > 40.0f) continue;
			const Block& block = world.BlockAt(at);
			BodyPart part;
			part.Tile = plain;
			if (dynamic_cast<const HarvesterBlock*>(&block))   // its arm goes round
			{
				const float turn = MachineBlock::Stopped(world, at) ? 0.0f : time * 2.4f;
				part.Half = { 0.62f, 0.035f, 0.07f };
				part.Center = vec3(at) + vec3(0.5f, 1.12f, 0.5f);
				part.Turn = glm::mat3(std::cos(turn), 0.0f, -std::sin(turn), 0.0f, 1.0f, 0.0f, std::sin(turn), 0.0f, std::cos(turn));
				part.Color = { 0.62f, 0.86f, 0.70f };
				lit(part);
			}
			else if (const Item* what = OrderAt(at))   // what it makes, above it
			{
				const float turn = time * 1.2f;
				const Look& look = LookOf(*what, tiles, plain);
				part.Half = vec3(0.12f);
				part.Center = vec3(at) + vec3(0.5f, 1.28f + 0.04f * std::sin(time * 2.0f), 0.5f);
				part.Turn = glm::mat3(std::cos(turn), 0.0f, -std::sin(turn), 0.0f, 1.0f, 0.0f, std::sin(turn), 0.0f, std::cos(turn));
				part.Tile = look.Tile;
				part.Color = look.Color;
				part.Glow = 0.5f;
				lit(part);
			}
		}
		// The breath of the lifts.
		for (const ivec3& at : m_Machines)
		{
			if (glm::length(vec3(at) - eye) > 40.0f || !dynamic_cast<const LiftBlock*>(&world.BlockAt(at)) || MachineBlock::Stopped(world, at)) continue;
			int high = 0;
			while (high < LiftBlock::kHigh && !world.TraitsAt(at + ivec3(0, high + 1, 0)).Solid) ++high;
			for (int i = 0; i < std::min(high * 3, 24); ++i)
			{
				const float turn = float(i) * 2.4f, up = std::fmod(time * 3.0f + float(i) * 0.73f, float(std::min(high, 8)));
				BodyPart part;
				part.Half = { 0.04f, 0.18f, 0.04f };
				part.Center = vec3(at) + vec3(0.5f + 0.4f * std::sin(turn), 1.0f + up, 0.5f + 0.4f * std::cos(turn));
				part.Tile = plain;
				part.Color = { 0.10f, 0.62f, 0.60f };
				part.Glow = 0.5f;
				out.push_back(part);
			}
		}
	}

	// "G x y z way stack|M x y z|C x y z item|..."
	std::string Freight::Save() const
	{
		std::ostringstream out;
		for (const auto& [at, good] : m_Goods) out << "G " << at.x << ' ' << at.y << ' ' << at.z << ' ' << good.Way << ' ' << good.What.Save() << '|';
		for (const ivec3& at : m_Machines) out << "M " << at.x << ' ' << at.y << ' ' << at.z << '|';
		for (const auto& [at, what] : m_Orders) out << "C " << at.x << ' ' << at.y << ' ' << at.z << ' ' << what->Key() << '|';
		return out.str();
	}

	void Freight::Load(const std::string& text, const ItemRegistry& items)
	{
		m_Goods.clear();
		m_Machines.clear();
		m_Orders.clear();
		std::istringstream parts(text);
		for (std::string part; std::getline(parts, part, '|');)
		{
			std::istringstream in(part);
			char kind = 0;
			ivec3 at;
			if (!(in >> kind >> at.x >> at.y >> at.z)) continue;
			if (kind == 'M') { m_Machines.insert(at); continue; }
			if (kind == 'C')
			{
				std::string key;
				if (const Item* what = in >> key ? items.Find(key) : nullptr) m_Orders[at] = what;
				continue;
			}
			Good good;
			std::string stack;
			if (!(in >> good.Way >> stack) || (good.What = ItemStack::Load(stack, items)).Empty() || m_Goods.size() >= kMost) continue;
			good.From = vec3(at) + vec3(0.5f, 1.0f, 0.5f);
			m_Goods[at] = good;
		}
	}
}
