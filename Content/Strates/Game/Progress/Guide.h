#pragma once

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
			const Item* Shown = nullptr;   // may be none
			std::string Text;
			enum class Way { Sought, Lucky, Bought } As = Way::Sought;   // told in that order: what one can count on first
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

		static const char* StationName(Station station);

	private:
		void AddRecipes(const RecipeBook& recipes);
		void AddBlocks(const BlockRegistry& blocks);
		void AddCreatures(const std::vector<CreatureKind>& kinds);
		void AddDeals();
		void AddNotes(const BlockRegistry& blocks);
		void Find(const std::string& key, Clue clue);
		void Note(const std::string& key, std::string text);

		const ItemRegistry& m_Items;
		std::vector<Page> m_Pages;   // by item
	};
}
