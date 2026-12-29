#include "Guide.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <map>
#include <set>

#include <Game/Blocks/BlockKinds.h>
#include <Game/Blocks/BlockRegistry.h>
#include <Game/Items/Archery.h>
#include <Game/Items/Armour.h>
#include <Game/Items/Brew.h>
#include <Game/Items/Company.h>
#include <Game/Items/Mantle.h>
#include <Game/Items/Rune.h>
#include <Game/Items/Tool.h>
#include <Game/Items/Trinket.h>
#include <Game/Items/Wing.h>
#include <Game/Session/Lodgings.h>
#include <Game/World/World.h>

namespace Strates
{
	namespace
	{
		struct Line { const char* Item; const char* Text; };

		// Where things are, when neither breaking or beating something nor kLies says it.
		const Line kPlaces[] = {
			{ "eclat_creux", "In the great rooms deep under the ground" },
			{ "os", "Great bones lie in some of the great rooms deep under the ground" },
			{ "ambre", "Around the great bones, deep under the ground" },
			{ "poussiere_etoile", "Stars fall on some nights, and stay on the ground" },
			{ "cle_donjon", "Dungeons: down a stair under four posts" },
			{ "borne", "One stands in each hamlet, and on the lookouts of the highest mountains" },
			{ "longue_vue", "On the lookouts of the highest mountains" },
			{ "medaille_hameau", "Hold a hamlet against a raid (Journal)" },
			{ "cruche_pleine", "Use a Clay Jug on water" },
			{ "raie_schiste", "Fishing, nearly anywhere" },
			{ "corallin", "Fishing, in hot countries" },
			{ "givrelle", "Fishing, in cold countries" },
			{ "anguille", "Fishing, at night above all" },
			{ "aveugline", "Fishing, in water under the ground" },
			{ "voilefin", "Fishing, in the Upper Fold" },
		};

		// Counted in the worlds themselves: see the file.
		const Guide::Lie kLies[] = {
#include "Whereabouts.inl"
		};

		// How things are used, when trying does not say it.
		const Line kUses[] = {
			{ "serpe_bois", "Cut a tree at its foot: all of it comes down. Crouch (Ctrl) to take one log only." },
			{ "presse", "Put it down, then right click it: far more can be made there. It also takes from the chests nearby." },
			{ "foyer", "Put it down, then right click it: it smelts and bakes. Coal goes in with the rest." },
			{ "infusoir", "Put it down, then right click it to brew potions." },
			{ "marmite", "Put it down, then right click it to cook meals that help for minutes." },
			{ "trempoir", "Hold a tool or a weapon and right click it: it upgrades it, or sets a rune in it." },
			{ "borne", "Right click it to name it, or to go to another one you know." },
			{ "pli", "Right click it: it leads to the Upper Fold, and back." },
			{ "four", "Right click it: it leads to the Kiln, and back." },
			{ "mangeoire", "Put what a creature likes in it: it comes, stays, and two of a kind have young ones." },
			{ "enseigne", "Put it in a closed room with a door, a bed and a light: someone moves in." },
			{ "lit", "Right click it at night to sleep until the morning." },
			{ "terreau", "Seeds grow on it. Three deep, they give the most." },
			{ "ligne", "Right click on water to throw it. When the float dives, right click again." },
			{ "bateau", "Right click on the water to put it down, then click it to get in. Ctrl to get out." },
			{ "wagonnet", "Right click on a rail to put it down, then click it to get in. Ctrl to get out." },
			{ "sel_trempe", "It pays for upgrades, at an Upgrade Stone." },
			{ "fleche", "A bow shoots them from the bag." },
			{ "grappin", "Aim at a wall and hold the right button." },
			{ "sifflet", "It calls your friends back from anywhere." },
			{ "couchage", "Right click at night, away from creatures: you sleep until the morning. A Bed is where you wake up if you faint, not this." },
			{ "baguette", "Right click a wall or a floor with it: one more layer of the same block, up to 9 at once, from your bag." },
			{ "grande_baguette", "Right click a wall or a floor with it: one more layer of the same block, up to 25 at once, from your bag." },
			{ "pinceau", "It paints plaster, glass and wool: right click them." },
			{ "noyau", "Link it to chests with Storage Cables, then open a Storage Terminal: all of them at once." },
			{ "terminal", "Linked to a Storage Core by cables, it shows every chest at once." },
			{ "fil", "It links chests, a Storage Core and a Storage Terminal." },
			{ "convoyeur", "It carries things, into chests too. A signal stops it." },
			{ "pousse", "Plant it on Moss, Dirt or Snow, with nothing above. In the light it becomes a tree." },
			{ "pousse_flute", "Plant it on Moss, Dirt or Snow, with nothing above. In the light it becomes a tall reed with a Glowing Bulb." },
			{ "pousse_ombelle", "Plant it on Moss, Dirt or Snow, with nothing above. In the light it becomes a parasol tree." },
			{ "engrais", "Right click a crop or a sapling: it grows at once. On Moss, grass and flowers come up." },
			{ "arroseur", "Crops and saplings up to 4 blocks around it grow twice as fast. A signal stops it." },
			{ "moissonneur", "It harvests the ripe crops around it." },
			{ "fabricant", "Show it what to make, and it makes it from what it is given." },
			{ "cle_donjon", "It opens the Locked Door of a dungeon." },
			{ "cruche", "Right click on water to fill it." },
			{ "cruche_pleine", "Right click to pour the water out." },
			{ "longue_vue", "Right click it: all the land around goes on your map. The higher it stands, the further it sees." },
			{ "sac_dos", "Right click to wear it: the bag has one more row." },
			{ "grand_sac", "Right click to wear it: the bag has two more rows." },
			{ "corde", "Use it on a Zipline Post, then on another one up to 96 blocks away. It takes a Rope for every 16 blocks." },
			{ "mannequin", "Strike it, or shoot it: it shows what each blow is worth, and how much that makes a second. Crouch to take it down." },
			{ "nasse", "Put it on the bed of a pond, a river or the sea: fish come in by themselves, up to 16. Right click to open it." },
			{ "meule", "Right click it: worn tools, weapons and shields are repaired there with what they are made of. Upgrades and runes stay." },
			{ "presentoir", "Right click with a thing in hand to show it to all; again to change it, or with an empty hand to take it back." },
			{ "epouvantail", "Hostile creatures no longer come by themselves within 24 blocks, above and below too. Raids, nests and bosses do not care." },
			{ "poteau_corde", "Tie a Rope from one post to another, then right click a post with anything else in hand: down is fast, up is slow. Jump to let go." },
			{ "fleur_cime", "A Cragfleece will do anything for it." },
			{ "tambour", "It calls a raid on a hamlet." },
		};

		const char* RealmName(int realm) { return realm == 1 ? "the Upper Fold" : realm == 2 ? "the Kiln" : ""; }

		// Where a kind of creature lives, asked to the kind itself.
		std::string Home(const CreatureKind& kind)
		{
			static const std::vector<std::string> countries = { "Aigue Meadow", "Slatewood Stand", "Coral Scrub", "Flutereed Marsh", "Coral Dunes", "Rime Heath", "Cinder Barrens", "Shiver Fields", "Parasol Wood", "Salt Pans" };
			if (!kind.Bell.empty() || !kind.Likes) return "";
			if (kind.Realm > 0) return std::string(" in ") + RealmName(kind.Realm);
			if (kind.Swims) return " in the sea";
			std::vector<std::string> day, night;
			for (const std::string& country : countries)
			{
				if (kind.Likes({ country, 0.0f, 0.0f, 1.0f })) day.push_back(country);
				if (kind.Likes({ country, 1.0f, 0.0f, 1.0f })) night.push_back(country);
			}
			const bool deep = kind.Likes({ countries[0], 0.0f, 0.0f, 0.0f }) || kind.Likes({ countries[0], 0.0f, 0.4f, 0.0f });
			if (day.empty() && kind.Likes({ countries[0], 0.0f, 0.0f, 1.0f, false, 150.0f })) return " high in the mountains";
			if (!deep && kind.Likes({ countries[0], 0.0f, 0.4f, 0.0f, false, 20.0f, "sable_os" })) return " among the great bones, deep under the ground";
			const std::vector<std::string>& out = day.empty() ? night : day;
			if (out.empty()) return deep ? " deep under the ground" : kind.Likes({ countries[0], 1.0f, 0.0f, 1.0f, true }) ? " on a Restless Night" : "";
			std::string where = out.size() <= 2 ? " in " + out[0] + (out.size() == 2 ? " and " + out[1] : "") : "";
			if (day.empty()) where += " at night";
			return where + (deep ? " or under the ground" : "");
		}

		std::string Often(float share) { return share > 0.9f ? "" : share > 0.45f ? " (about half the time)" : std::format(" (about 1 in {:.0f})", 1.0f / share); }
	}

	const char* Guide::StationName(Station station)
	{
		switch (station)
		{
		case Station::Hand: return "By hand";
		case Station::Press: return "Crafting Table";
		case Station::Hearth: return "Furnace";
		case Station::Still: return "Brewing Pot";
		case Station::Pot: return "Cooking Pot";
		case Station::Trade: return "Trader";
		default: return "";
		}
	}

	Guide::Guide(const BlockRegistry& blocks, const ItemRegistry& items, const RecipeBook& recipes, const std::vector<CreatureKind>& kinds) : m_Items(items), m_Pages(items.Count())
	{
		for (std::size_t id = 0; id < items.Count(); ++id)
		{
			const Item& item = items.Get(ItemId(id));
			if (dynamic_cast<const Tool*>(&item) && item.Wide() == 0) m_Tools.push_back(&item);
			if (const auto* carried = dynamic_cast<const BlockItem*>(&item); carried && *StationName(carried->Builds().GetStation())) m_Stations.emplace(carried->Builds().GetStation(), &item);
		}
		// The least lifetime first: the easiest to make.
		std::stable_sort(m_Tools.begin(), m_Tools.end(), [](const Item* a, const Item* b) { return a->Lifetime() < b->Lifetime(); });
		AddRecipes(recipes);
		for (const Line& line : kPlaces) Find(line.Item, { nullptr, line.Text });
		AddBlocks(blocks);
		AddCreatures(kinds);
		AddDeals();
		for (const Line& line : kUses) Note(line.Item, line.Text);
		AddNotes();
		for (Page& page : m_Pages) std::stable_sort(page.Found.begin(), page.Found.end(), [](const Clue& a, const Clue& b) { return a.As < b.As; });
	}

	const Item* Guide::ToolFor(const Block& block) const
	{
		if (block.Hardness() < 0.0f) return nullptr;
		const auto first = std::find_if(m_Tools.begin(), m_Tools.end(), [&](const Item* tool) { return tool->BreakingSpeed(block) > 1.0f && tool->Harvests(block); });
		return first != m_Tools.end() ? *first : nullptr;
	}

	const Item* Guide::StationItem(Station station) const
	{
		const auto it = m_Stations.find(station);
		return station != Station::Hand && it != m_Stations.end() ? it->second : nullptr;
	}

	std::vector<Guide::Lie> Guide::Lies(std::string_view block)
	{
		std::vector<Lie> out;
		for (const Lie& lie : kLies) if (block == lie.Block) out.push_back(lie);
		return out;
	}

	std::string Guide::WhereIs(const Item& block)
	{
		std::string out;
		for (const Lie& lie : Lies(block.Key()))
		{
			if (!out.empty()) out += '\n';
			out += lie.Realm == 1 ? "Upper Fold" : lie.Realm == 2 ? "The Kiln" : "Home World";
			if (lie.Open) out += lie.Realm == 0 && lie.High < kSeaLevel ? ", on the sea bed" : ", on the ground";
			else out += std::format(", layers {} to {}", lie.Low, lie.High) + (lie.Best >= 0 ? std::format(", most near {}", lie.Best) : "");
			if (lie.Realm == 0) out += *lie.Countries ? std::string(". Biomes: ") + lie.Countries : std::string(". Any biome");
			else if (*lie.Countries) out += std::string(". Biomes: ") + lie.Countries;
		}
		return out;
	}

	void Guide::Find(const std::string& key, Clue clue) { if (const Item* item = m_Items.Find(key)) m_Pages[item->Id()].Found.push_back(std::move(clue)); }
	void Guide::Note(const std::string& key, std::string text) { if (const Item* item = m_Items.Find(key)) m_Pages[item->Id()].Notes.push_back(std::move(text)); }

	void Guide::AddRecipes(const RecipeBook& recipes)
	{
		for (const Recipe& recipe : recipes.All())
		{
			if (recipe.Where == Station::Trade)
			{
				std::string price;
				for (const Layer& layer : recipe.Pile) price += std::format("{}{} {}", price.empty() ? "" : " and ", layer.Count, layer.What->Name());
				Find(recipe.Result->Key(), { nullptr, "Some Traders: " + price, Clue::Way::Bought });
				continue;
			}
			m_Pages[recipe.Result->Id()].Made.push_back(&recipe);
			for (const Layer& layer : recipe.Pile)
				if (auto& used = m_Pages[layer.What->Id()].Used; used.empty() || used.back() != &recipe) used.push_back(&recipe);
		}
	}

	void Guide::AddBlocks(const BlockRegistry& blocks)
	{
		// Each one is broken many times, to see what it leaves.
		constexpr int kTimes = 300;
		const World nowhere(blocks);
		Random dice(7);
		for (std::size_t id = 1; id < blocks.Count(); ++id)
		{
			const Block& block = blocks.Get(BlockId(id));
			const bool sown = dynamic_cast<const CropBlock*>(&block) != nullptr;
			std::map<std::string, int> left;
			for (int i = 0; i < kTimes; ++i)
			{
				std::set<std::string> once;
				for (const Drop& drop : block.Leaves({ nowhere, { 0, 30, 0 }, sown ? std::uint8_t(CropBlock::kRipe) : std::uint8_t(0) }, dice)) if (!drop.Item.empty() && drop.Count > 0) once.insert(drop.Item);
				for (const std::string& key : once) ++left[key];
			}
			const Item* shown = m_Items.Find(block.Key());
			const Item* tool = ToolFor(block);
			const std::string with = !tool ? "" : block.Grade() > 0 ? ", with at least the " + tool->Name() : ", best with a " + tool->Name();
			for (const auto& [key, times] : left)
			{
				const Item* item = m_Items.Find(key);
				if (!item) continue;
				if (key == block.Key())
				{
					// Worth saying only of what is not made.
					if (m_Pages[item->Id()].Made.empty() && !sown) Find(key, { shown, "Lies in the world: break it to take it" + with, Clue::Way::Sought, tool });
					continue;
				}
				if (block.Name() == item->Name()) continue;   // the same thing, in another state
				const float share = float(times) / float(kTimes);
				const char* chest = block.Key() == "cache" ? "In a Sealed Chest" : block.Key() == "reliquaire_ouvert" ? "In a Guarded Chest" : block.Key() == "tresor" ? "In a Dungeon Chest" : block.Key() == "coffre_cle" ? "In a Key Chest" : nullptr;
				std::string text = chest ? chest : sown ? "Plant " + block.Name() + " and wait for it to ripen" : "Break " + block.Name();
				Find(key, { shown, text + (sown ? "" : Often(share)) + (sown || chest ? "" : with), chest ? Clue::Way::Lucky : Clue::Way::Sought, sown || chest ? nullptr : tool,
					sown ? "once ripe" : share > 0.9f ? "" : std::format("1 in {:.0f}", std::max(2.0f, 1.0f / share)) });
			}
		}
	}

	void Guide::AddCreatures(const std::vector<CreatureKind>& kinds)
	{
		constexpr int kTimes = 200;
		Random dice(11);
		for (const CreatureKind& kind : kinds)
		{
			const std::unique_ptr<Creature> who = kind.Make();
			const std::string home = Home(kind);
			std::map<std::string, int> left;
			for (int i = 0; i < kTimes; ++i) if (const Drop drop = who->Leaves(dice); !drop.Item.empty()) ++left[drop.Item];
			for (const auto& [key, times] : left) Find(key, { nullptr, "Beat " + (kind.Name.starts_with("The ") ? kind.Name : "a " + kind.Name) + home + Often(float(times) / float(kTimes)) });
			if (*who->Craves()) Note(who->Craves(), std::format("A {}{} likes it: feed it {} times and it is your friend.", kind.Name, home, Creature::kTrust));
			if (*who->Sheds()) Find(who->Sheds(), { nullptr, "A tame " + kind.Name + " gives some now and then" });
			if (!kind.Bell.empty())
			{
				const std::string where = kind.Realm > 0 ? std::string(" in ") + RealmName(kind.Realm) : kind.Highest < 1000.0f ? std::format(" under height {:.0f}", kind.Highest) : "";
				Note(kind.Bell, "Right click" + where + " to call " + kind.Name + ". Be ready.");
			}
		}
		for (const EliteTrait& trait : EliteTraits()) Find(trait.Relic, { nullptr, std::format("Beat a {} elite: three gems turn over it", trait.Name) });
		Find("noyau_elite", { nullptr, "Beat an elite creature: three gems turn over it" });
	}

	void Guide::AddDeals()
	{
		for (const Trade& trade : Lodgings::Trades())
			for (const Trade::Deal& deal : trade.Deals)
			{
				const Item* price = m_Items.Find(deal.For);
				const Item* more = deal.And ? m_Items.Find(deal.And) : nullptr;
				if (price) Find(deal.Gives, { nullptr, std::format("A {} living in your house: {} {}{}", trade.Name, deal.Price, price->Name(), more ? std::format(" and {} {}", deal.More, more->Name()) : ""), Clue::Way::Bought });
			}
	}

	void Guide::AddNotes()
	{
		for (std::size_t id = 0; id < m_Items.Count(); ++id)
		{
			const Item& item = m_Items.Get(ItemId(id));
			std::vector<std::string>& notes = m_Pages[id].Notes;
			const auto say = [&](std::string text) { notes.push_back(std::move(text)); };
			if (const auto* food = dynamic_cast<const Food*>(&item))
			{
				std::string gives;
				for (const auto& [much, what] : { std::pair{ food->Warmth(), "warmth" }, { food->Vigour(), "health" }, { food->Breath(), "breath" } }) if (much > 0.0f) gives += std::format("{}{:.0f} {}", gives.empty() ? "" : ", ", much, what);
				say("Right click to eat it: " + gives + ".");
			}
			else if (const auto* meal = dynamic_cast<const Meal*>(&item)) say("Right click to eat it: " + meal->Told() + ".");
			else if (const auto* brew = dynamic_cast<const Brew*>(&item)) say("Right click to drink it: " + brew->Told() + ".");
			else if (const auto* rune = dynamic_cast<const Rune*>(&item)) say("Set it at an Upgrade Stone, the thing in hand: " + rune->Told() + ".");
			else if (const auto* trinket = dynamic_cast<const Trinket*>(&item)) say("Right click to wear it: " + trinket->Told() + ".");
			else if (const auto* wing = dynamic_cast<const Wing*>(&item)) say("It has its own place in the bag: " + wing->Told() + ".");
			else if (const auto* piece = dynamic_cast<const Armour*>(&item)) say("Right click to wear it. The three pieces together: " + piece->Of().Told + ".");
			else if (dynamic_cast<const Mantle*>(&item)) say("Right click to wear it: it keeps the cold and the blows out.");
			else if (dynamic_cast<const Collar*>(&item)) say("Right click a friend to put it on.");
			else if (dynamic_cast<const Burin*>(&item)) say("Hold the left button on stone and veins.");
			else if (dynamic_cast<const Serpe*>(&item)) say("Hold the left button on wood and plants.");
			else if (dynamic_cast<const Racloir*>(&item)) say("Hold the left button on dirt, sand and snow.");
			else if (item.Guards() > 0.0f) say("On your belt, a weapon in hand: hold the right button to raise it.");
			else if (dynamic_cast<const Bow*>(&item)) say("Hold the right button to draw it, let go to shoot. It needs arrows.");
			else if (const auto* carried = dynamic_cast<const BlockItem*>(&item); carried && dynamic_cast<const CropBlock*>(&carried->Builds()))
			{
				say("1. Dig off the green Moss, or put down some Dirt.");
				say("2. Right click the bare Dirt with the seeds in hand.");
				say(item.Key() == "perlune" ? "3. Wait: this one grows in the dark. Right click it once it is ripe." : "3. Wait: it needs light. Right click it once it is ripe.");
				say("4. It grows again by itself. Hold the button to pick a whole row.");
			}
		}
	}

	std::vector<const Item*> Guide::Matching(std::string_view text) const
	{
		const auto low = [](std::string_view from) { std::string out(from); for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c))); return out; };
		const std::string sought = low(text);
		std::vector<const Item*> out;
		for (std::size_t id = 0; id < m_Items.Count(); ++id)
			if (const Item& item = m_Items.Get(ItemId(id)); m_Pages[id].Known() && low(item.Name()).find(sought) != std::string::npos) out.push_back(&item);
		return out;
	}
}
