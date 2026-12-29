#include "Armour.h"
#include "Facts.h"

#include <sstream>

#include <Game/Render/Sprites.h>

namespace Strates
{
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

	std::vector<Pixel> Armour::Picture(const TileSet&, int size) const { return Sprites::Draw(m_Part == Part::Head ? "helmet" : m_Part == Part::Legs ? "leggings" : "boots", m_Set->Color, m_Set->Edge, size); }

	void Armour::Tell(const ItemStack& /*stack*/, Lines& out) const
	{
		if (m_Boons.Warding > 0.0f) out.push_back("Blows hurt " + Facts::Percent(m_Boons.Warding) + " less");
		if (m_Boons.Insulation > 0.0f) out.push_back("Keeps " + Facts::Percent(m_Boons.Insulation) + " of the warmth in");
		if (m_Boons.Dig > 0.0f) out.push_back("Digs " + Facts::Percent(m_Boons.Dig) + " faster");
		if (m_Boons.Pace > 0.0f) out.push_back("Walks " + Facts::Percent(m_Boons.Pace) + " faster");
		out.push_back("All three: " + m_Set->Told);
	}
}
