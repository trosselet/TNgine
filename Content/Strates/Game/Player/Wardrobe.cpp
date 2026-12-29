#include "Wardrobe.h"

#include "Player.h"

#include <Game/Items/Mantle.h>

namespace Strates::Wardrobe
{
	namespace
	{
		int Charm(Place place) { return int(place) - int(Place::CharmA); }
		bool IsCharm(Place place) { return Charm(place) >= 0 && Charm(place) < Trinket::kWorn; }
		int Part(Place place) { return int(place) - int(Place::Head); }

		ItemStack& Of(Player& player, Place place)
		{
			if (place == Place::Shoulders) return player.Worn;
			if (place == Place::Wing) return player.Sail;
			if (place == Place::Back) return player.Pack;
			return IsCharm(place) ? player.Trinkets[std::size_t(Charm(place))] : player.Suit[std::size_t(Part(place))];
		}
	}

	const ItemStack& At(const Player& player, Place place) { return Of(const_cast<Player&>(player), place); }

	bool Fits(Place place, const Item& item)
	{
		if (place == Place::Shoulders) return dynamic_cast<const Mantle*>(&item);
		if (place == Place::Wing) return dynamic_cast<const Wing*>(&item);
		if (place == Place::Back) return dynamic_cast<const Backpack*>(&item);
		if (IsCharm(place)) return dynamic_cast<const Trinket*>(&item);
		const auto* piece = dynamic_cast<const Armour*>(&item);
		return piece && int(piece->Goes()) == Part(place);
	}

	std::string_view Shadow(Place place)
	{
		static constexpr std::array<std::string_view, kPlaces> kNames = { "coat", "wing", "backpack", "ring", "ring", "ring", "helmet", "leggings", "boots" };
		return kNames[std::size_t(place)];
	}

	std::string Told(const Player& player, Place place)
	{
		static constexpr std::array<std::string_view, kPlaces> kEmpty = { "Coat", "Wing: hold the jump in the air to fly", "Backpack: more room in the bag",
			"Ring, bead or fang", "Ring, bead or fang", "Ring, bead or fang", "Helmet", "Leggings", "Boots" };
		const Item* worn = At(player, place).What;
		if (!worn) return std::string(kEmpty[std::size_t(place)]);
		if (const auto* wing = dynamic_cast<const Wing*>(worn)) return worn->Name() + ": " + wing->Told();
		if (const auto* pack = dynamic_cast<const Backpack*>(worn)) return worn->Name() + ": " + pack->Told();
		if (const auto* trinket = dynamic_cast<const Trinket*>(worn)) return worn->Name() + ": " + trinket->Told();
		if (const auto* piece = dynamic_cast<const Armour*>(worn)) return worn->Name() + ". " + piece->Of().Name + " Set: " + piece->Of().Told;
		return worn->Name();
	}

	Outcome PutOn(Player& player, Place place, int slot)
	{
		Inventory& bag = player.Bag();
		const Item* item = bag.At(slot).What;
		if (bag.At(slot).Empty() || !Fits(place, *item)) return Outcome::Nothing;
		ItemStack& worn = Of(player, place);
		if (worn.What == item) return Outcome::Nothing;
		if (IsCharm(place)) for (const ItemStack& one : player.Trinkets) if (one.What == item) return Outcome::Twice;
		Inventory after = bag;
		after.TakeOne(slot);
		if (place == Place::Back) { if (!Backpack::Change(worn, static_cast<const Backpack*>(item), after)) return Outcome::Full; }
		else
		{
			if (!worn.Empty() && !after.Put(worn)) return Outcome::Full;
			worn = { item, 1, 0 };
		}
		bag = after;
		return Outcome::Done;
	}

	Outcome PutOn(Player& player, int slot)
	{
		const ItemStack& stack = player.Bag().At(slot);
		if (stack.Empty()) return Outcome::Nothing;
		int found = -1;
		for (int i = kPlaces - 1; i >= 0; --i)
			if (Fits(Place(i), *stack.What) && (found < 0 || At(player, Place(i)).Empty() || !At(player, Place(found)).Empty())) found = i;
		return found < 0 ? Outcome::Nothing : PutOn(player, Place(found), slot);
	}

	Outcome TakeOff(Player& player, Place place)
	{
		ItemStack& worn = Of(player, place);
		if (worn.Empty()) return Outcome::Nothing;
		if (place == Place::Back) return Backpack::Change(worn, nullptr, player.Bag()) ? Outcome::Done : Outcome::Full;
		if (!player.Bag().Put(worn)) return Outcome::Full;
		worn = {};
		return Outcome::Done;
	}
}
