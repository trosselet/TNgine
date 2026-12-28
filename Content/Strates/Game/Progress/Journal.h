#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <Game/Blocks/Block.h>

namespace Strates
{
	// What the journal hears about.
	enum class Deed : std::uint8_t { Own, Fell, Reach, Open, Ride, Tame, Help, Upgrade, Learn, Endure, Raise, Breed, Host, Engrave, Sow };   // has it in the bag, brings down, goes there, opens a chest, rides, makes a friend, does an errand, upgrades a tool, chooses a talent, holds out a night, a friend that reaches a rank, a young one born, someone who moves in, a rune set, seeds planted

	struct Goal
	{
		const char* Key;
		int Chapter;
		const char* Title;
		const char* Hint;
		Deed What;
		const char* Of;            // which item, creature, place...; empty: any
		int Count;
		Drop Reward;
	};

	// Things to aim for, from the first tools to the great creatures. Nothing is locked behind them: they
	// are found in any order, and each gives something once.
	class Journal
	{
	public:
		static constexpr int kChapters = 5;
		static const char* ChapterName(int chapter);
		static const std::vector<Goal>& All();

		void Reach(Deed what, int level);   // the best so far, for those that are not counted
		void Note(Deed what, const std::string& of, int count = 1);
		// Looks at what is carried.
		void Look(const std::function<int(const char* item)>& carried);

		bool IsDone(std::size_t goal) const { return m_Done[goal]; }                 // and its reward given
		int Progress(std::size_t goal) const { return m_Progress[goal]; }
		int Done() const;
		// The first one reached whose reward is still to be given; -1: none.
		int Due() const;
		void Finish(int goal) { m_Done[std::size_t(goal)] = true; }
		// What to do next, in a chapter or in all; -1: nothing left.
		int Next(int chapter = -1) const;

		std::string Save() const;                                                     // "key progress done ..."
		void Load(const std::string& text);

	private:
		std::vector<int> m_Progress = std::vector<int>(All().size(), 0);
		std::vector<bool> m_Done = std::vector<bool>(All().size(), false);
	};
}
