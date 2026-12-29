#include "LostBags.h"

#include <cmath>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates
{
	using glm::vec3;

	bool LostBags::Leave(const vec3& at, Inventory& from)
	{
		Bag lost{ at, {} };
		for (int slot = Inventory::kBelt; slot < from.Slots(); ++slot)
		{
			ItemStack part = from.At(slot);
			if ((part.Count /= 2) <= 0) continue;
			for (int i = 0; i < part.Count; ++i) from.TakeOne(slot);
			lost.What.push_back(part);
		}
		if (lost.What.empty()) return false;
		if (m_All.size() >= kMost) m_All.erase(m_All.begin());
		m_All.push_back(std::move(lost));
		return true;
	}

	LostBags::Found LostBags::Collect(const vec3& by, Inventory& to)
	{
		for (std::size_t i = 0; i < m_All.size(); ++i)
		{
			Bag& bag = m_All[i];
			if (glm::length(bag.At - by) > kReach) continue;
			bool moved = false;
			for (ItemStack& stack : bag.What)
			{
				const int left = to.Add(*stack.What, stack.Count);
				moved |= left < stack.Count;
				stack.Count = left;
			}
			std::erase_if(bag.What, [](const ItemStack& stack) { return stack.Empty(); });
			if (bag.What.empty()) { m_All.erase(m_All.begin() + std::ptrdiff_t(i)); return Found::All; }
			if (moved) return Found::Some;
		}
		return Found::Nothing;
	}

	void LostBags::Build(const World& world, const vec3& eye, std::uint16_t cloth, float time, std::vector<BodyPart>& out) const
	{
		constexpr float kSeen = 70.0f;
		for (const Bag& bag : m_All)
		{
			if (glm::length(bag.At - eye) > kSeen) continue;
			const std::uint8_t light = world.GetLight(BlockAt(bag.At + vec3(0.0f, 0.4f, 0.0f)));
			const glm::mat3 turn(glm::rotate(glm::mat4(1.0f), 0.6f, vec3(0.0f, 1.0f, 0.0f)));
			const auto add = [&](const vec3& at, const vec3& half, const vec3& color, float glow = 0.0f)
			{
				BodyPart part;
				part.Center = bag.At + turn * at;
				part.Half = half;
				part.Turn = turn;
				part.Color = color;
				part.Tile = cloth;
				part.Glow = glow;
				part.Sky = float(light >> 4) / 15.0f;
				part.Lamp = float(light & 15) / 15.0f;
				out.push_back(part);
			};
			const vec3 sack(0.86f, 0.42f, 0.34f), dark(0.52f, 0.26f, 0.26f), buckle(0.98f, 0.82f, 0.46f);
			add({ 0.0f, 0.25f, 0.0f }, { 0.25f, 0.25f, 0.17f }, sack);
			add({ 0.0f, 0.44f, 0.0f }, { 0.27f, 0.08f, 0.19f }, dark);        // the flap
			add({ 0.0f, 0.15f, 0.20f }, { 0.15f, 0.10f, 0.05f }, dark);       // a pocket
			add({ 0.0f, 0.36f, 0.20f }, { 0.04f, 0.05f, 0.015f }, buckle);
			add({ 0.0f, 0.95f + 0.07f * std::sin(time * 2.4f), 0.0f }, vec3(0.055f), buckle, 1.0f);   // seen from afar, and in the dark
		}
	}

	std::string LostBags::Save() const
	{
		std::ostringstream out;
		for (const Bag& bag : m_All)
		{
			out << bag.At.x << ' ' << bag.At.y << ' ' << bag.At.z << ' ' << bag.What.size() << ' ';
			for (const ItemStack& stack : bag.What) out << stack.Save() << ' ';
		}
		return out.str();
	}

	void LostBags::Load(const std::string& text, const ItemRegistry& items)
	{
		m_All.clear();
		std::istringstream in(text);
		std::size_t count = 0;
		for (Bag bag; m_All.size() < kMost && in >> bag.At.x >> bag.At.y >> bag.At.z >> count; bag.What.clear())
		{
			std::string one;
			for (std::size_t i = 0; i < count && in >> one; ++i) if (const ItemStack stack = ItemStack::Load(one, items); !stack.Empty()) bag.What.push_back(stack);
			if (!bag.What.empty()) m_All.push_back(bag);
		}
	}
}
