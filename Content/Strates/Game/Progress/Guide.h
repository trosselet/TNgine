#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <Game/Creatures/Bestiary.h>
#include <Game/Items/Recipe.h>

namespace Strates
{
	class BlockRegistry;

	// How to get each thing, and what it is good for. Nearly all of it is read from the game itself (recipes, what
	// blocks and creatures leave, deals), so that it cannot say anything else than what happens; the rest, where
	// things lie and how they are used, is told in Guide.cpp.
	class Guide
	{
	public:
		struct Clue
		{
			const Item* Shown = nullptr;   // the block it comes from; may be none
			std::string Text;
			enum class Way { Sought, Lucky, Bought } As = Way::Sought;   // told in that order: what one can count on first
			const Item* With = nullptr;    // the first tool good for that block; none: any hand does
			std::string Share;             // a word or two on it: how often
		};

		struct Page
		{
			std::vector<const Recipe*> Made, Used;   // what makes it, and what it goes into
			std::vector<Clue> Found;                 // the other ways to get it
			std::vector<std::string> Notes;          // how it is used
			bool Known() const { return !Made.empty() || !Found.empty(); }
		};

		Guide(const BlockRegistry& blocks, const ItemRegistry& items, const RecipeBook& recipes, const std::vector<CreatureKind>& kinds);

		const Page& Of(const Item& item) const { return m_Pages[item.Id()]; }
		// Those one can get whose name holds that text, in the order of the game.
		std::vector<const Item*> Matching(std::string_view text) const;

		// Where a block lies in one of the worlds as they are made.
		struct Lie { const char* Block; int Realm, Low, High, Best; bool Open; const char* Countries; };   // Best: the layer with the most, -1 when they are even; Open: on the ground; no country: nearly all
		static std::vector<Lie> Lies(std::string_view block);
		// The same in words: the world, the layers, the countries. A line for each world; empty when it lies nowhere.
		static std::string WhereIs(const Item& block);

		// The first tool, from the easiest to make, that is quick on a block and leaves it whole. None when a hand is as good.
		const Item* ToolFor(const Block& block) const;
		static const char* StationName(Station station);
		// What to stand at for these recipes. None for those made by hand.
		const Item* StationItem(Station station) const;

	private:
		void AddRecipes(const RecipeBook& recipes);
		void AddBlocks(const BlockRegistry& blocks);
		void AddCreatures(const std::vector<CreatureKind>& kinds);
		void AddDeals();
		void AddNotes();
		void Find(const std::string& key, Clue clue);
		void Note(const std::string& key, std::string text);

		const ItemRegistry& m_Items;
		std::vector<Page> m_Pages;   // by item
		std::vector<const Item*> m_Tools;          // the easiest first
		std::map<Station, const Item*> m_Stations;
	};
}
