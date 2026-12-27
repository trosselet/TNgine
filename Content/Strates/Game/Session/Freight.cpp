#include "Freight.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	namespace { const ivec3 kUp(0, 1, 0); }

	const ConveyorBlock* Freight::ConveyorAt(const World& world, const ivec3& at) { return dynamic_cast<const ConveyorBlock*>(&world.BlockAt(at)); }

	void Freight::Notice(const ivec3& at, const Block& block)
	{
		if (dynamic_cast<const PullerBlock*>(&block) || dynamic_cast<const LiftBlock*>(&block)) m_Machines.insert(at);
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

	void Freight::Update(const World& world, float dt)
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
		if ((m_NextPull -= dt) <= 0.0f) { m_NextPull = kPullEvery; Pull(world); }
	}

	void Freight::Pull(const World& world)
	{
		for (auto it = m_Machines.begin(); it != m_Machines.end();)
		{
			const ivec3 at = *it;
			if (!world.IsLoaded(at)) { ++it; continue; }
			const Block& block = world.BlockAt(at);
			if (!dynamic_cast<const PullerBlock*>(&block))
			{
				if (dynamic_cast<const LiftBlock*>(&block)) ++it;
				else it = m_Machines.erase(it);
				continue;
			}
			++it;
			const std::uint8_t meta = world.GetMeta(at);
			const ivec3 way = DirectedMachine::Way(meta);
			Inventory* chest = ChestAt ? ChestAt(at - way) : nullptr;
			if (!chest || chest->IsEmpty() || m_Goods.size() >= kMost || !world.IsLoaded(at + way) || MachineBlock::Stopped(world, at)) continue;
			for (int slot = 0; slot < Inventory::kSlots; ++slot)
			{
				ItemStack one = chest->At(slot);
				if (one.Empty()) continue;
				one.Count = 1;
				if (HandTo(world, at + way, way, { one, 0.0f, {} }, Exit(at, meta))) { chest->TakeOne(slot); break; }
				if (!ChestAt(at + way)) break;   // a conveyor that is busy is so for all of them
			}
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

	// "G x y z way stack|M x y z|..."
	std::string Freight::Save() const
	{
		std::ostringstream out;
		for (const auto& [at, good] : m_Goods) out << "G " << at.x << ' ' << at.y << ' ' << at.z << ' ' << good.Way << ' ' << good.What.Save() << '|';
		for (const ivec3& at : m_Machines) out << "M " << at.x << ' ' << at.y << ' ' << at.z << '|';
		return out.str();
	}

	void Freight::Load(const std::string& text, const ItemRegistry& items)
	{
		m_Goods.clear();
		m_Machines.clear();
		std::istringstream parts(text);
		for (std::string part; std::getline(parts, part, '|');)
		{
			std::istringstream in(part);
			char kind = 0;
			ivec3 at;
			if (!(in >> kind >> at.x >> at.y >> at.z)) continue;
			if (kind == 'M') { m_Machines.insert(at); continue; }
			Good good;
			std::string stack;
			if (!(in >> good.Way >> stack) || (good.What = ItemStack::Load(stack, items)).Empty() || m_Goods.size() >= kMost) continue;
			good.From = vec3(at) + vec3(0.5f, 1.0f, 0.5f);
			m_Goods[at] = good;
		}
	}
}
