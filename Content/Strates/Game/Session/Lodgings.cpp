#include "Lodgings.h"

#include <algorithm>
#include <set>
#include <sstream>

#include <Game/Blocks/ShapedBlocks.h>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	namespace
	{
		constexpr float kStep = 1.0f;   // seconds between two looks
		constexpr int kBright = 7;

		// Nothing goes through that cell along that axis: layers, slabs and steps make a roof as good as cubes,
		// and a slit under the eaves does not matter.
		bool Seals(const World& world, const ivec3& at, int axis)
		{
			const BlockTraits& traits = world.TraitsAt(at);
			if (!traits.Solid) return false;
			if (!traits.Shaped && !traits.Layered) return true;
			const BoxList boxes = world.BoxesAt(at);
			const int u = (axis + 1) % 3, v = (axis + 2) % 3;
			int shut = 0;
			for (int i = 0; i < 16; ++i)
			{
				const float a = (float(i % 4) + 0.5f) * 0.25f, b = (float(i / 4) + 0.5f) * 0.25f;
				shut += std::any_of(boxes.begin(), boxes.end(), [&](const CellBox& box) { return box.Low[u] <= a && a <= box.High[u] && box.Low[v] <= b && b <= box.High[v]; });
			}
			return shut >= 12;
		}
	}

	const std::vector<Trade>& Lodgings::Trades()
	{
		// The first one that suits the room; the last one suits any.
		static const std::vector<Trade> trades = {
			{ "garde", "Guard", Station::Hand, "ratelier", "fleche", 2, { { { "fleche", 12, "eclat_ferrane", 3 }, { "fronde", 1, "eclat_ferrane", 2 }, { "breuvage_pierre", 1, "plaque_ferrane", 1 },
				{ "fleche_ardente", 8, "plaque_ferrane", 2 }, { "fleche_givre", 8, "plaque_verdine", 1 }, { "tambour", 1, "plaque_ferrane", 2 } } }, "garde", true },
			{ "brasseur", "Brewer", Station::Still, "", "fiole", 2, { { { "fiole", 4, "eclat_luminelle", 1 }, { "infusion", 2, "epi_thermelle", 9 }, { "breuvage_baume", 1, "nectar", 2 },
				{ "breuvage_pierre", 1, "eclat_ferrane", 3 }, { "breuvage_foulee", 2, "plaque_ferrane", 2 }, { "breuvage_ardeur", 2, "plaque_verdine", 1 } } } },
			{ "cuisinier", "Cook", Station::Pot, "", "galette", 2, { { { "galette", 2, "epi_thermelle", 6 }, { "filet_grille", 2, "plaque_ferrane", 3 }, { "ragout", 1, "racine_rouge", 5 },
				{ "tarte_baies", 2, "baie_givre", 9 }, { "tourte", 2, "plaque_ferrane", 3 }, { "festin", 1, "plaque_aurine", 1 } } } },
			{ "eleveur", "Rancher", Station::Trough, "", "feuillet", 2, { { { "feuillet", 3, "epi_thermelle", 6 }, { "nectar", 2, "clochelume", 10 }, { "soie_pli", 1, "eclat_verdine", 4 },
				{ "fourrure_givre", 1, "plaque_ferrane", 2 }, { "collier_ferrane", 1, "eclat_ferrane", 10 }, { "sifflet", 1, "plaque_ferrane", 2 } } } },
			{ "forgeron", "Smith", Station::Hearth, "", "eclat_ferrane", 2, { { { "plaque_ferrane", 2, "eclat_ferrane", 6 }, { "eclat_braisite", 3, "planches", 16 }, { "eclat_verdine", 2, "plaque_ferrane", 3 },
				{ "plaque_verdine", 1, "plaque_ferrane", 4 }, { "sel_trempe", 1, "plaque_verdine", 1 }, { "plaque_aurine", 1, "plaque_verdine", 2 } } } },
			{ "conteur", "Scholar", Station::Hand, "bibliotheque", "eclat_luminelle", 1, { { { "eclat_luminelle", 3, "feuillet", 4 }, { "echo", 1, "eclat_luminelle", 24 }, { "sel_trempe", 1, "eclat_creux", 4 },
				{ "poussiere_etoile", 1, "sel_trempe", 2 }, { "perle", 3, "echo", 1 }, { "coeur_strate", 2, "echo", 1, "plaque_aurine", 1 } } } },
			{ "batisseur", "Builder", Station::Press, "", "planches", 6, { { { "planches", 24, "eclat_ferrane", 4 }, { "vitrail", 12, "eclat_luminelle", 3 }, { "lampion", 6, "eclat_braisite", 5 },
				{ "marqueterie", 16, "plaque_ferrane", 1 }, { "nacre", 16, "eclat_luminelle", 3 }, { "echelle", 12, "planches", 10 } } } },
			{ "fermier", "Farmer", Station::Hand, "", "epi_thermelle", 3, { { { "epi_thermelle", 8, "eclat_braisite", 10 }, { "racine_rouge", 2, "epi_thermelle", 4 }, { "courge_fruit", 2, "epi_thermelle", 5 },
				{ "piment_feu", 3, "eclat_ferrane", 4 }, { "baie_givre", 4, "eclat_ferrane", 6 }, { "nectar", 4, "plaque_ferrane", 3 } } } },
		};
		return trades;
	}

	Room Lodgings::Survey(const World& world, const ivec3& sign)
	{
		Room room;
		std::set<Key> seen{ KeyOf(sign) };
		std::vector<ivec3> open{ sign };
		std::vector<ivec3> doors;
		bool door = false, bed = false, light = false, shared = false;
		std::size_t does = Trades().size() - 1;
		const auto meets = [&](const ivec3& at)
		{
			const Block& block = world.BlockAt(at);
			const Station station = block.GetStation();
			bed |= station == Station::Rest;
			light |= block.Traits().LightEmitted >= kBright;
			shared |= station == Station::Home && at != sign;
			if (station == Station::Shelf && !room.Chest) room.Chest = at;
			for (std::size_t i = 0; i < does; ++i)
				if (const Trade& trade = Trades()[i]; trade.Works != Station::Hand ? trade.Works == station : block.Key() == trade.Block) does = i;
		};
		for (std::size_t next = 0; next < open.size(); ++next)
		{
			const ivec3 at = open[next];
			meets(at);
			if (int(open.size()) > kCells) return room;
			for (int way = 0; way < 6; ++way)
			{
				const int axis = way / 2;
				ivec3 there = at;
				there[axis] += way % 2 ? 1 : -1;
				if (seen.contains(KeyOf(there))) continue;
				const bool opening = dynamic_cast<const OpeningBlock*>(&world.BlockAt(there)) != nullptr;
				door |= opening;
				if (opening) doors.push_back(there);
				if (opening || Seals(world, there, axis)) meets(there);
				else if (!Seals(world, at, axis)) { seen.insert(KeyOf(there)); open.push_back(there); }
			}
		}
		room.Cells = int(open.size());
		room.Does = does;
		// The first place where one stands, the nearest to the sign.
		Body body;
		body.Width = 0.7f;
		body.Height = 1.5f;
		bool stands = false;
		for (const ivec3& at : open)
			if (const vec3 feet = vec3(at) + vec3(0.5f, 0.02f, 0.5f); at != sign && !stands && world.TraitsAt(at - ivec3(0, 1, 0)).Solid && !body.Overlaps(world, feet)) { room.Floor = feet; stands = true; }
		// Outside a door: the ground three steps away, a little higher or lower.
		for (const ivec3& at : doors)
			for (const ivec3& way : { ivec3(1, 0, 0), ivec3(-1, 0, 0), ivec3(0, 0, 1), ivec3(0, 0, -1) })
			{
				if (seen.contains(KeyOf(at + way)) || Seals(world, at + way, way.x ? 0 : 2)) continue;
				for (const int far : { 3, 2 }) for (const int up : { 0, -1, 1, -2, 2 })
					if (const ivec3 there = at + way * far + ivec3(0, up, 0); !room.Porch && !seen.contains(KeyOf(there)) && world.TraitsAt(there - ivec3(0, 1, 0)).Solid && !world.TraitsAt(there).Fluid)
						if (const vec3 feet = vec3(there) + vec3(0.5f, 0.02f, 0.5f); !body.Overlaps(world, feet)) { room.Porch = feet; room.Entrance = at; }
			}
		room.Lacks = room.Cells < kSmallest || !stands ? Room::Lack::Space : !door ? Room::Lack::Door : !bed ? Room::Lack::Bed : !light ? Room::Lack::Light : shared ? Room::Lack::Shared : Room::Lack::Nothing;
		return room;
	}

	int Lodgings::Lodgers() const { return int(std::count_if(m_Homes.begin(), m_Homes.end(), [](const auto& home) { return home.second.Does >= 0; })); }

	std::optional<ivec3> Lodgings::Village(const World& world, const vec3& near, float reach) const
	{
		int around = 0;
		std::optional<ivec3> best;
		float nearest = reach;
		for (const auto& [key, home] : m_Homes)
		{
			const ivec3 sign(key[0], key[1], key[2]);
			const float far = glm::length(vec3(sign) - near);
			if (home.Does < 0 || far > reach) continue;
			++around;
			if (far < nearest) { nearest = far; best = sign; }
		}
		if (around < kVillage) return std::nullopt;
		const Room room = Survey(world, *best);
		return room.Porch ? room.Entrance : *best;
	}

	std::string Lodgings::Say(const World& world, const ivec3& sign) const
	{
		const auto known = m_Homes.find(KeyOf(sign));
		const Room room = Survey(world, sign);
		switch (room.Lacks)
		{
		case Room::Lack::Walls: return "This room is open somewhere, or too big";
		case Room::Lack::Space: return "This room is too small";
		case Room::Lack::Door: return "This room needs a door";
		case Room::Lack::Bed: return "This room needs a bed";
		case Room::Lack::Light: return "This room needs a light";
		case Room::Lack::Shared: return "One House Sign is enough for a room";
		case Room::Lack::Nothing: break;
		}
		if (known != m_Homes.end() && known->second.Does >= 0) return std::string("The ") + Trades()[std::size_t(known->second.Does)].Name + " lives here";
		if (Lodgers() >= kMost) return "Nobody else looks for a house";
		return std::string("A good room. A ") + Trades()[room.Does].Name + " will come soon";
	}

	void Lodgings::Tend(const World& world, Population& creatures, const ItemRegistry& items, const ivec3& sign, Home& home, int day)
	{
		const Room room = Survey(world, sign);
		const bool fit = room.Lacks == Room::Lack::Nothing;
		if (home.Does < 0)
		{
			home.Since = fit && Lodgers() < kMost ? home.Since + kStep : 0.0f;
			if (home.Since < kComes) return;
			home = {};
			home.Does = int(room.Does);
			home.Day = day;
			if (Tells) Tells(std::string("A ") + Trades()[room.Does].Name + " moved in");
			if (OnMovedIn) OnMovedIn();
		}
		const Trade& trade = Trades()[std::size_t(home.Does)];
		if (!fit)
		{
			if ((home.Since += kStep) < kLeaves) return;
			if (home.Placed) creatures.Leave(home.At);
			home = {};
			if (Tells) Tells(std::string("The ") + trade.Name + " left: the room is no longer fit to live in");
			return;
		}
		home.Since = 0.0f;
		if (!home.Placed || !creatures.IsAbout(home.At))
		{
			home.At = trade.Outside && room.Porch ? *room.Porch : room.Floor;
			home.Placed = true;
			Creature& who = creatures.Add(*creatures.Find(trade.Kind), home.At);
			who.House = home.Does;
			who.Home = home.At;
		}
		// Carried far off, or fallen somewhere: it finds its way back.
		creatures.EachOne([&](Creature& who, const CreatureKind&) { if (who.House >= 0 && who.Home == home.At && glm::length(who.GetBody().Position - home.At) > 22.0f) { who.GetBody().Position = home.At; who.GetBody().Velocity = vec3(0.0f); } });
		// Something for the house, each day; no more than three days of it wait.
		home.Day = std::max(home.Day, day - 3);
		Inventory* chest = room.Chest && ChestAt ? ChestAt(*room.Chest) : nullptr;
		if (const Item* gift = items.Find(trade.Gift); chest && gift) for (; home.Day < day; ++home.Day) chest->Add(*gift, trade.Gifts);
	}

	void Lodgings::Update(const World& world, Population& creatures, const ItemRegistry& items, const vec3& player, int day, float dt)
	{
		if ((m_Wait -= dt) > 0.0f) return;
		m_Wait = kStep;
		for (auto it = m_Homes.begin(); it != m_Homes.end();)
		{
			const ivec3 sign(it->first[0], it->first[1], it->first[2]);
			// All of the room must be there to be looked at.
			const bool about = glm::length(vec3(sign) - player) < kNear && world.IsLoaded(sign + ivec3(12, 0, 12)) && world.IsLoaded(sign + ivec3(-12, 0, 12)) && world.IsLoaded(sign + ivec3(12, 0, -12)) && world.IsLoaded(sign + ivec3(-12, 0, -12));
			if (!about) { ++it; continue; }
			if (world.BlockAt(sign).GetStation() != Station::Home)
			{
				if (it->second.Placed) creatures.Leave(it->second.At);
				if (it->second.Does >= 0 && Tells) Tells(std::string("The ") + Trades()[std::size_t(it->second.Does)].Name + " left");
				it = m_Homes.erase(it);
				continue;
			}
			Tend(world, creatures, items, sign, it->second, day);
			++it;
		}
	}

	std::optional<ivec3> Lodgings::SignOf(const Creature& who) const
	{
		for (const auto& [key, home] : m_Homes) if (home.Placed && home.At == who.Home) return ivec3(key[0], key[1], key[2]);
		return std::nullopt;
	}

	std::string Lodgings::TitleOf(const ivec3& sign) const
	{
		const auto home = m_Homes.find(KeyOf(sign));
		return home == m_Homes.end() || home->second.Does < 0 ? "" : Trades()[std::size_t(home->second.Does)].Name;
	}

	std::vector<const Recipe*> Lodgings::Offers(const ivec3& sign, const ItemRegistry& items) const
	{
		if (m_Books.empty())
			for (const Trade& trade : Trades())
			{
				RecipeBook& book = m_Books.emplace_back(items);
				for (const Trade::Deal& deal : trade.Deals)
				{
					std::vector<std::pair<std::string, int>> price{ { deal.For, deal.Price } };
					if (deal.And) price.emplace_back(deal.And, deal.More);
					book.Add(Station::Barter, deal.Gives, deal.Count, price);
				}
			}
		std::vector<const Recipe*> out;
		const auto home = m_Homes.find(KeyOf(sign));
		if (home == m_Homes.end() || home->second.Does < 0) return out;
		for (const Recipe& recipe : m_Books[std::size_t(home->second.Does)].All()) if (int(out.size()) < Shown(home->second)) out.push_back(&recipe);
		return out;
	}

	int Lodgings::UntilMore(const ivec3& sign) const
	{
		const auto home = m_Homes.find(KeyOf(sign));
		return home == m_Homes.end() || Shown(home->second) == 6 ? 0 : kTrust - home->second.Traded % kTrust;
	}

	void Lodgings::Traded(const ivec3& sign) { if (const auto home = m_Homes.find(KeyOf(sign)); home != m_Homes.end()) ++home->second.Traded; }

	std::string Lodgings::Save() const
	{
		std::ostringstream out;
		for (const auto& [at, home] : m_Homes) out << at[0] << ' ' << at[1] << ' ' << at[2] << ' ' << (home.Does < 0 ? "-" : Trades()[std::size_t(home.Does)].Key) << ' ' << home.Traded << ' ' << home.Day << ' ';
		return out.str();
	}

	void Lodgings::Load(const std::string& text)
	{
		m_Homes.clear();
		std::istringstream in(text);
		std::string does;
		for (Key at; in >> at[0] >> at[1] >> at[2] >> does;)
		{
			Home home;
			if (!(in >> home.Traded >> home.Day)) break;
			for (std::size_t i = 0; i < Trades().size(); ++i) if (does == Trades()[i].Key) home.Does = int(i);
			m_Homes[at] = home;
		}
	}
}
