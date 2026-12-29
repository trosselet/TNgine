#include "Journal.h"

#include <algorithm>
#include <sstream>

namespace Strates
{
	const char* Journal::ChapterName(int chapter)
	{
		static const char* const names[kChapters] = { "First days", "Underground", "Far and wide", "Machines", "The great ones" };
		return names[chapter];
	}

	const std::vector<Goal>& Journal::All()
	{
		static const std::vector<Goal> all = {
			{ "bois", 0, "Gather wood", "Hold the left button on a trunk", Deed::Own, "lamellier", 4, { "feuillete", 2 } },
			{ "presse", 0, "Make a Crafting Table", "Open the bag with E", Deed::Own, "presse", 1, { "hampe", 6 } },
			{ "pioche", 0, "Make a Stone Pickaxe", "Yellow stone and sticks, at the table; a wooden one is made in the bag", Deed::Own, "burin_ocrelle", 1, { "lampion", 6 } },
			{ "foyer", 0, "Make a Furnace", "Violet stone, and blue clay from high hills or 20 blocks down", Deed::Own, "foyer", 1, { "eclat_braisite", 8 } },
			{ "lit", 0, "Make a Bed", "Sleep in it when it is dark", Deed::Own, "lit", 1, { "infusion", 2 } },
			{ "coffre", 0, "Make a Chest", "Tables use what is in the chests nearby", Deed::Own, "rangement", 1, { "planches", 20 } },
			{ "sac_dos", 0, "Make a Small Backpack", "Rope is made by hand from leaves and a stick; right click the backpack to wear it", Deed::Own, "sac_dos", 1, { "lampion", 4 } },
			{ "graines", 0, "Find Grain Seeds", "Break Tall Grass: one in eight or so holds some", Deed::Own, "thermelle", 1, { "thermelle", 4 } },
			{ "semer", 0, "Plant seeds", "Dig off the Moss, then right button on the Dirt below, seeds in hand", Deed::Sow, "", 1, { "epi_thermelle", 2 } },
			{ "pain", 0, "Bake Flat Bread", "When the grain is tall and golden, right click it, and bake it in a Furnace", Deed::Own, "galette", 1, { "epi_thermelle", 6 } },
			{ "pousse", 0, "Find a Tree Sapling", "Leaves hold some, 1 in 20; planted on Moss, it becomes a tree", Deed::Own, "pousse", 1, { "engrais", 4 } },
			{ "talent", 0, "Choose a talent", "Rank 3 in a calling, then K", Deed::Learn, "", 1, { "infusion", 2 } },

			{ "fer", 1, "Smelt an Iron Plate", "Raw iron lies below the sea level", Deed::Own, "plaque_ferrane", 1, { "eclat_ferrane", 6 } },
			{ "pioche_fer", 1, "Make an Iron Pickaxe", "It can dig jade and glow crystal", Deed::Own, "burin_ferrane", 1, { "eclat_verdine", 3 } },
			{ "cache", 1, "Open a Sealed Chest", "Four broken posts mark a hidden stair", Deed::Open, "cache", 1, { "eclat_luminelle", 4 } },
			{ "lame", 1, "Make a sword", "It also strikes those beside the one you aim at", Deed::Own, "lame_ferrane", 1, { "infusion", 2 } },
			{ "bouclier", 1, "Make a Wooden Shield", "On your belt, the right button raises it, sword in hand", Deed::Own, "bouclier_bois", 1, { "planches", 12 } },
			{ "borne", 2, "Know two Travel Stones", "One stands in each hamlet; use it, then go from one to the other", Deed::Reach, "borne", 2, { "infusion", 2 } },
			{ "casque", 2, "Make an Iron Helmet", "Three pieces of the same matter are worth more together", Deed::Own, "casque_ferrane", 1, { "plaque_ferrane", 3 } },
			{ "marmite", 2, "Make a Cooking Pot", "Iron and clay; its meals help for minutes", Deed::Own, "marmite", 1, { "racine", 3 } },
			{ "festin", 3, "Make a Great Feast", "One of each crop, from four countries", Deed::Own, "festin", 1, { "sel_trempe", 3 } },
			{ "donjon", 3, "Open a Dungeon Chest", "Down a stair under four posts; the key is in there", Deed::Open, "tresor", 1, { "sel_trempe", 3 } },
			{ "gardien", 1, "Open a Guarded Chest", "In towers and wells; beat its guards first", Deed::Open, "reliquaire_ouvert", 1, { "infusion", 3 } },
			{ "pioche_jade", 1, "Make a Jade Pickaxe", "Smelt raw jade into plates", Deed::Own, "burin_verdine", 1, { "echo", 1 } },
			{ "arc", 1, "Make a Bow", "Sticks and leaves; it needs arrows", Deed::Own, "arc_bois", 1, { "fleche", 12 } },
			{ "rune", 2, "Set a rune", "In a weapon, a tool or a shield, at an Upgrade Stone", Deed::Engrave, "", 1, { "sel_trempe", 2 } },
			{ "grappin", 1, "Make a Grappling Hook", "Aim at a wall and hold the right button", Deed::Own, "grappin", 1, { "plaque_ferrane", 3 } },
			{ "trempe", 1, "Upgrade a tool", "At an Upgrade Stone, with Upgrade Salt", Deed::Upgrade, "", 1, { "sel_trempe", 3 } },

			{ "bateau", 2, "Row a Boat", "Planks and sticks; use it on the water", Deed::Ride, "bateau", 1, { "ligne", 1 } },
			{ "perle", 2, "Find a Pearl", "Shells lie on the bottom of the sea", Deed::Own, "perle", 1, { "infusion", 2 } },
			{ "masque", 2, "Make a Diving Mask", "Glass, kelp and a pearl", Deed::Own, "masque", 1, { "gousse_perlune", 4 } },
			{ "service", 2, "Do an errand", "Talk to the people of a hamlet", Deed::Help, "", 1, { "breuvage_foulee", 1 } },
			{ "ami", 2, "Tame a creature", "Each one likes a food of its own", Deed::Tame, "", 1, { "nectar", 3 } },
			{ "dos_mousse", 2, "Tame a Mossback", "It likes Sea Grass, and carries you under water", Deed::Tame, "dos_mousse", 1, { "perle", 2 } },
			{ "sifflet", 2, "Make a Whistle", "It calls your friends back from anywhere", Deed::Own, "sifflet", 1, { "nectar", 2 } },
			{ "rang_ami", 2, "Raise a friend to rank 3", "It fights beside you; Ctrl and use tells it what to do", Deed::Raise, "", 3, { "collier_ferrane", 1 } },
			{ "eclat_creux", 2, "Find a Cave Crystal", "Great rooms lie deep under the ground", Deed::Own, "eclat_creux", 1, { "lampion", 8 } },
			{ "ambre", 2, "Find Amber", "It shines around great bones, deep under the ground", Deed::Own, "ambre", 1, { "racine_rouge", 6 } },
			{ "mangeoire", 2, "Make a Trough", "Put what a creature likes in it: it comes and stays", Deed::Own, "mangeoire", 1, { "epi_thermelle", 12 } },
			{ "petit", 2, "Have a young one born", "Two of a kind around a full Trough", Deed::Breed, "", 1, { "nectar", 4 } },
			{ "lustre", 2, "Make a Hanging Lamp", "It hangs from a ceiling, or from a Chain", Deed::Own, "lustre", 1, { "chaine", 6 } },
			{ "logis", 2, "Have someone move in", "A House Sign in a closed room, with a door, a bed and a light", Deed::Host, "", 1, { "lampion", 8 } },
			{ "village", 3, "Found a village of five", "What stands in the room decides what they do", Deed::Host, "", 5, { "sel_trempe", 5 } },
			{ "carriere", 2, "Find an Old Quarry", "A great stepped pit", Deed::Reach, "Old Quarry", 1, { "plaque_ferrane", 4 } },
			{ "fort", 2, "Find an Old Keep", "Four towers around a hall", Deed::Reach, "Old Keep", 1, { "breuvage_pierre", 2 } },
			{ "viaduc", 2, "Find a Viaduct", "Its rails still work", Deed::Reach, "Viaduct", 1, { "rail_vif", 8 } },
			{ "guet", 2, "Climb to a Lookout", "On the highest mountains; its lens shows the land around", Deed::Reach, "Lookout", 1, { "plume", 2 } },
			{ "toison", 2, "Ride a Cragfleece", "It lives on the summits and likes Peak Flowers; no fall hurts you on its back", Deed::Ride, "toison_cime", 1, { "fleur_cime", 3 } },
			{ "corde", 2, "Ride a zipline", "Two Zipline Posts, one higher than the other, and Rope: use one post with it, then the other", Deed::Ride, "poteau_corde", 1, { "corde", 6 } },
			{ "cendres", 2, "Walk the Cinder Barrens", "A hot and dark country", Deed::Reach, "Cinder Barrens", 1, { "ecaille_braise", 2 } },
			{ "glaces", 2, "Walk the Shiver Fields", "Bring a warm coat", Deed::Reach, "Shiver Fields", 1, { "fourrure_givre", 2 } },
			{ "pli", 2, "Go to the Upper Fold", "A Fold Stone leads there", Deed::Reach, "Upper Fold", 1, { "plume", 1 } },

			{ "wagonnet", 3, "Ride a Cart", "Put it on rails", Deed::Ride, "wagonnet", 1, { "rail", 24 } },
			{ "convoyeur", 3, "Make a Conveyor", "It carries things into chests", Deed::Own, "convoyeur", 1, { "convoyeur", 8 } },
			{ "arroseur", 2, "Make a Sprinkler", "Crops around it grow twice as fast", Deed::Own, "arroseur", 1, { "engrais", 8 } },
			{ "moissonneur", 3, "Make a Harvester", "It works the fields for you", Deed::Own, "moissonneur", 1, { "epi_thermelle", 12 } },
			{ "fabricant", 3, "Make a Crafter", "Show it what to make", Deed::Own, "fabricant", 1, { "plaque_ferrane", 4 } },
			{ "noyau", 3, "Make a Storage Core", "All your chests in one place", Deed::Own, "noyau", 1, { "fil", 12 } },
			{ "poche", 3, "Make a Pocket Terminal", "Your chests, from anywhere near", Deed::Own, "terminal_poche", 1, { "plaque_aurine", 2 } },

			{ "raid", 3, "Hold a hamlet against a raid", "They come some nights; a Raid Drum calls them", Deed::Fell, "raid", 1, { "medaille_hameau", 1 } },
			{ "elite", 3, "Bring down an elite creature", "Three gems turn over it, and it is worth three", Deed::Fell, "elite", 1, { "sel_trempe", 3 } },
			{ "morterrain", 4, "Beat the caller of the Deep Bell", "Iron, an echo stone and glow shards", Deed::Fell, "morterrain", 1, { "breuvage_baume", 2 } },
			{ "sous_chant", 4, "Beat what the Blind Bell wakes", "Ring it far below the ground", Deed::Fell, "sous_chant", 1, { "sel_trempe", 4 } },
			{ "four", 4, "Go down to the Kiln", "A Kiln Gate leads there; it takes an Ember Core", Deed::Reach, "The Kiln", 1, { "breuvage_four", 2 } },
			{ "cobalt", 4, "Make a Cobalt Plate", "Blue veins in the walls of the Kiln", Deed::Own, "plaque_cobalt", 1, { "plaque_cobalt", 2 } },
			{ "cru", 4, "Beat The Unfired", "Ring the Kiln Bell in the Kiln. Frost cracks it while it is hot", Deed::Fell, "cru", 1, { "sel_trempe", 6 } },
			{ "long_pli", 4, "Beat what the High Bell wakes", "Ring it in the Upper Fold", Deed::Fell, "long_pli", 1, { "sel_trempe", 4 } },
			{ "inextinguible", 4, "Beat The Quenchless", "Lure it onto its own fire", Deed::Fell, "inextinguible", 1, { "plaque_aurine", 6 } },
			{ "couronne", 4, "Beat The Waning Crown", "Strike its golden lights back at it", Deed::Fell, "couronne", 1, { "sel_trempe", 6 } },
			{ "vieille_geode", 4, "Beat The Old Geode", "Ring the Crystal Bell, then have it roll into a wall", Deed::Fell, "vieille_geode", 1, { "sel_trempe", 5 } },
			{ "marteau_geode", 4, "Make a Geode Hammer", "It digs nine blocks at a time", Deed::Own, "marteau_geode", 1, { "plaque_aurine", 3 } },
			{ "veillee", 4, "Hold out a Restless Night", "Beat five night creatures and see the morning", Deed::Endure, "", 1, { "infusion", 4 } },
			{ "aile", 4, "Make a Silk Wing", "Fold silk and feathers; it has its own place in the bag", Deed::Own, "aile_pli", 1, { "brasier", 6 } },
			{ "etoile", 4, "Make a Star Charm", "Stars fall on some nights", Deed::Own, "charme_etoile", 1, { "sel_trempe", 3 } },
		};
		return all;
	}

	void Journal::Reach(Deed what, int level)
	{
		const auto& all = All();
		for (std::size_t i = 0; i < all.size(); ++i) if (all[i].What == what) m_Progress[i] = std::max(m_Progress[i], std::min(level, all[i].Count));
	}

	void Journal::Note(Deed what, const std::string& of, int count)
	{
		const auto& all = All();
		for (std::size_t i = 0; i < all.size(); ++i)
			if (all[i].What == what && (!*all[i].Of || of == all[i].Of)) m_Progress[i] = std::min(m_Progress[i] + count, all[i].Count);
	}

	void Journal::Look(const std::function<int(const char*)>& carried)
	{
		const auto& all = All();
		for (std::size_t i = 0; i < all.size(); ++i)
			if (all[i].What == Deed::Own && m_Progress[i] < all[i].Count) m_Progress[i] = std::max(m_Progress[i], std::min(carried(all[i].Of), all[i].Count));
	}

	int Journal::Done() const { return int(std::count(m_Done.begin(), m_Done.end(), true)); }

	int Journal::Due() const
	{
		for (std::size_t i = 0; i < m_Done.size(); ++i) if (!m_Done[i] && m_Progress[i] >= All()[i].Count) return int(i);
		return -1;
	}

	int Journal::Next(int chapter) const
	{
		for (std::size_t i = 0; i < m_Done.size(); ++i) if (!m_Done[i] && (chapter < 0 || All()[i].Chapter == chapter)) return int(i);
		return -1;
	}

	std::string Journal::Save() const
	{
		std::ostringstream out;
		for (std::size_t i = 0; i < m_Done.size(); ++i) if (m_Progress[i] > 0) out << All()[i].Key << ' ' << m_Progress[i] << ' ' << m_Done[i] << ' ';
		return out.str();
	}

	void Journal::Load(const std::string& text)
	{
		std::istringstream in(text);
		std::string key;
		int progress;
		bool done;
		while (in >> key >> progress >> done)
			for (std::size_t i = 0; i < m_Done.size(); ++i)
				if (key == All()[i].Key) { m_Progress[i] = std::min(progress, All()[i].Count); m_Done[i] = done; }
	}
}
