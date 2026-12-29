#include "Trinket.h"
#include "Facts.h"

#include <algorithm>

#include <Game/Render/Sprites.h>

namespace Strates
{
	Boons& Boons::operator+=(const Boons& other)
	{
		Leaps += other.Leaps;
		Climbs |= other.Climbs;
		Glides |= other.Glides;
		Warding = 1.0f - (1.0f - Warding) * (1.0f - other.Warding);
		Mends += other.Mends;
		Slips |= other.Slips;
		Reach += other.Reach;
		Dig += other.Dig;
		Force += other.Force;
		Pace += other.Pace;
		Swims += other.Swims;
		Clear |= other.Clear;
		Fireproof |= other.Fireproof;
		Insulation = std::min(1.0f, Insulation + other.Insulation);
		Lungs = std::min(1.0f, Lungs + other.Lungs);
		Ballast = std::min(1.0f, Ballast + other.Ballast);
		Finds += other.Finds;
		Veins |= other.Veins;
		Blows += other.Blows;
		Aim += other.Aim;
		Spoils += other.Spoils;
		Fury += other.Fury;
		Pierce += other.Pierce;
		return *this;
	}

	Boons Trinket::Sum(const Set& worn)
	{
		Boons sum;
		for (const ItemStack& one : worn)
			if (const auto* trinket = dynamic_cast<const Trinket*>(one.What)) sum += trinket->Worth();
		return sum;
	}

	bool Trinket::Use(UseContext& context) const
	{
		if (!context.Trinkets || !context.Bag) return false;
		Set& worn = *context.Trinkets;
		for (const ItemStack& one : worn) if (one.What == this) { context.Told = "You already wear one"; return false; }
		auto place = std::find_if(worn.begin(), worn.end(), [](const ItemStack& one) { return one.Empty(); });
		if (place == worn.end())
		{
			if (context.Bag->Add(*worn.front().What, 1) > 0) return false;   // no room for the old one
			std::rotate(worn.begin(), worn.begin() + 1, worn.end());
			place = worn.end() - 1;
		}
		*place = { this, 1, 0 };
		context.Told = Name() + ": " + m_Told;
		return true;
	}

	std::vector<Pixel> Trinket::Picture(const TileSet&, int size) const { return Sprites::DrawFor(Key(), m_Shape == Shape::Bead ? "bead" : m_Shape == Shape::Ring ? "ring" : "fang", m_Color, size); }

	void Trinket::Tell(const ItemStack& /*stack*/, Lines& out) const { out.push_back(m_Told); }
}
