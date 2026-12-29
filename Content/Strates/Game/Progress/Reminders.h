#pragma once

#include <string>
#include <vector>

#include <Game/Items/Recipe.h>

namespace Strates
{
	// The recipes one keeps in view while looking for what goes into them. One leaves once it is made.
	class Reminders
	{
	public:
		static constexpr std::size_t kMost = 3;

		struct Need { const Item* What; int Has, Wants; bool Met() const { return Has >= Wants; } };

		bool Holds(const Recipe& recipe) const;
		// Kept, or no longer; the oldest makes room for a new one.
		void Toggle(const Recipe& recipe);
		void Drop(const Recipe& recipe);
		const std::vector<const Recipe*>& All() const { return m_All; }   // of the book: they last as long as it does
		// What it takes, each thing once, and how much of it there is in all of these.
		static std::vector<Need> Needs(const Recipe& recipe, const std::vector<const Inventory*>& from);

		// "result number;": the number is that of the recipe among those of the same thing.
		std::string Save(const RecipeBook& book) const;
		void Load(const std::string& text, const RecipeBook& book);

	private:
		std::vector<const Recipe*> m_All;
	};
}
