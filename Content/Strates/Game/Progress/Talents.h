#pragma once

#include <string>
#include <vector>

#include <Game/Items/Boons.h>

#include "Callings.h"

namespace Strates
{
	// A gift one picks when a calling is high enough: they come two by two, and only one of the two is kept.
	struct Talent
	{
		const char* Key;
		Calling Of;
		int Rank;            // the calling must have reached it
		const char* Name;
		const char* Told;
		Boons Worth;
	};

	class Talents
	{
	public:
		static const std::vector<Talent>& All();   // the two of a pair follow each other
		static std::size_t Rival(std::size_t talent) { return talent ^ 1u; }

		bool Has(std::size_t talent) const { return m_Has[talent]; }
		static bool Reached(std::size_t talent, const Callings& callings) { return callings.Rank(All()[talent].Of) >= All()[talent].Rank; }
		// Whether taking it means letting the other one go.
		bool Swaps(std::size_t talent) const { return !m_Has[talent] && m_Has[Rival(talent)]; }
		// False, and nothing changes, when it is out of reach or already there.
		bool Take(std::size_t talent, const Callings& callings);
		// Pairs that could be chosen from and were not.
		int Waiting(const Callings& callings) const;
		Boons Sum() const;

		std::string Save() const;                  // "key key ..."
		void Load(const std::string& text);

	private:
		std::vector<bool> m_Has = std::vector<bool>(All().size(), false);
	};
}
