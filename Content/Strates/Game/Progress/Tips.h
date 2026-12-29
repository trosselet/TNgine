#pragma once

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace Strates
{
	class Block;
	class Item;

	// What one is doing and going through, as far as advice goes.
	struct Situation
	{
		std::function<int(const char*)> Has;       // how many of a thing in the bag
		float Night = 0.0f, Warmth = 100.0f, Vigour = 100.0f, Breath = 100.0f;
		int Free = 32;                             // places left in the bag
		float Left = 1.0f;                         // share of the life of what is held
		const Block* Digging = nullptr;            // being broken now
		const Item* Held = nullptr;
		bool Hamlet = false;                       // one is near
		bool Outside = true;                       // in the first world
	};

	struct Tip
	{
		const char* Key;
		const char* Icon;   // an item
		const char* Text;
		std::function<bool(const Situation&)> When;
	};

	// Advice given when it is of use: each one once in a world, one at a time, with some quiet in between.
	// To add one: a line in Tips.cpp.
	class Tips
	{
	public:
		static constexpr float kShown = 11.0f, kQuiet = 12.0f;   // seconds

		static const std::vector<Tip>& All();

		void Update(const Situation& now, float dt);
		const Tip* Current() const { return On ? m_Current : nullptr; }
		float Age() const { return m_Age; }

		std::string Save() const;
		void Load(const std::string& text);

		bool On = true;   // off: nothing is told, and nothing counts as told

	private:
		std::set<std::string> m_Told;
		bool m_Begun = false;           // what was so at the very first look needs no telling
		const Tip* m_Current = nullptr;
		float m_Age = 0.0f, m_Wait = 0.0f;
	};
}
