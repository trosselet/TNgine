#include "Armour.h"

#include <cmath>
#include <sstream>

namespace Strates
{
	using glm::vec2, glm::vec3;

	const char* Armour::PartName(Part part)
	{
		constexpr const char* kNames[] = { "Head", "Legs", "Feet" };
		return kNames[int(part)];
	}

	const ArmourSet* Armour::Whole(const Suit& worn)
	{
		const ArmourSet* set = nullptr;
		for (const ItemStack& one : worn)
		{
			const auto* piece = dynamic_cast<const Armour*>(one.What);
			if (!piece || (set && set != &piece->Of())) return nullptr;
			set = &piece->Of();
		}
		return set;
	}

	Boons Armour::Sum(const Suit& worn)
	{
		Boons sum;
		for (const ItemStack& one : worn) if (const auto* piece = dynamic_cast<const Armour*>(one.What)) sum += piece->Worth();
		if (const ArmourSet* set = Whole(worn)) sum += set->Whole;
		return sum;
	}

	std::string Armour::Save(const Suit& worn)
	{
		std::string out;
		for (const ItemStack& one : worn) if (!one.Empty()) out += one.What->Key() + ' ';
		return out;
	}

	Armour::Suit Armour::Load(const std::string& text, const ItemRegistry& items)
	{
		Suit suit;
		std::istringstream in(text);
		for (std::string key; in >> key;)
			if (const auto* piece = dynamic_cast<const Armour*>(items.Find(key))) suit[std::size_t(piece->Goes())] = { piece, 1, 0 };
		return suit;
	}

	bool Armour::Use(UseContext& context) const
	{
		if (!context.Suit || !context.Bag) return false;
		ItemStack& place = (*context.Suit)[std::size_t(m_Part)];
		if (place.What == this) { context.Told = "You already wear it"; return false; }
		if (!place.Empty() && context.Bag->Add(*place.What, 1) > 0) return false;   // no room for the old one
		place = { this, 1, 0 };
		const ArmourSet* set = Whole(*context.Suit);
		context.Told = set ? set->Name + " Set: " + set->Told : Name() + " on";
		return true;
	}

	std::vector<Pixel> Armour::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const auto shade = [&](bool edge) { return (edge ? m_Set->Edge : m_Set->Color) * (1.12f - 0.22f * p.y - 0.16f * std::abs(p.x)); };
			const float side = std::abs(p.x);
			if (m_Part == Part::Head)
			{
				// A round cap in two beds, a slot for the eyes, a ridge on top.
				if (side < 0.10f && p.y < -0.46f && p.y > -0.88f) return shade(true);
				if (p.y < 0.0f ? glm::length(p / vec2(0.72f, 0.70f)) > 1.0f : side > 0.72f || p.y > 0.66f) return vec3(-1.0f);
				if (p.y > 0.12f && side < 0.40f) return p.y < 0.30f ? shade(true) : vec3(-1.0f);
				return shade(p.y > -0.10f && p.y < 0.12f);
			}
			if (m_Part == Part::Legs)
			{
				// A belt, and two legs with a plate at the knee.
				if (p.y < -0.78f || p.y > 0.86f || side > 0.60f) return vec3(-1.0f);
				if (p.y < -0.52f) return shade(true);
				if (p.y > -0.18f && side < 0.12f) return vec3(-1.0f);
				return shade(p.y > 0.10f && p.y < 0.34f && side > 0.18f);
			}
			// Two boots, turned outwards, on thick soles.
			if (side < 0.08f || p.y < -0.50f || p.y > 0.62f || side > (p.y > 0.12f ? 0.90f : 0.54f)) return vec3(-1.0f);
			return shade(p.y > 0.44f || p.y < -0.30f);
		});
	}
}
