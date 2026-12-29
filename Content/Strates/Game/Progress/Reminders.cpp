#include "Reminders.h"

#include <algorithm>
#include <sstream>

namespace Strates
{
	bool Reminders::Holds(const Recipe& recipe) const { return std::find(m_All.begin(), m_All.end(), &recipe) != m_All.end(); }

	void Reminders::Toggle(const Recipe& recipe)
	{
		if (Holds(recipe)) { Drop(recipe); return; }
		if (m_All.size() >= kMost) m_All.erase(m_All.begin());
		m_All.push_back(&recipe);
	}

	void Reminders::Drop(const Recipe& recipe) { std::erase(m_All, &recipe); }

	std::vector<Reminders::Need> Reminders::Needs(const Recipe& recipe, const std::vector<const Inventory*>& from)
	{
		std::vector<Need> out;
		for (const Layer& layer : recipe.Pile)
		{
			const auto same = std::find_if(out.begin(), out.end(), [&](const Need& need) { return need.What == layer.What; });
			if (same != out.end()) { same->Wants += layer.Count; continue; }
			int has = 0;
			for (const Inventory* one : from) has += one->CountOf(*layer.What);
			out.push_back({ layer.What, has, layer.Count });
		}
		return out;
	}

	std::string Reminders::Save(const RecipeBook& book) const
	{
		std::string text;
		for (const Recipe* kept : m_All)
		{
			int number = 0;
			for (const Recipe& recipe : book.All())
			{
				if (&recipe == kept) { text += kept->Result->Key() + " " + std::to_string(number) + ";"; break; }
				number += recipe.Result == kept->Result;
			}
		}
		return text.empty() ? "-" : text;
	}

	void Reminders::Load(const std::string& text, const RecipeBook& book)
	{
		m_All.clear();
		std::istringstream all(text);
		for (std::string one; std::getline(all, one, ';') && m_All.size() < kMost;)
		{
			std::istringstream in(one);
			std::string key;
			int number = 0;
			if (!(in >> key >> number)) continue;
			for (const Recipe& recipe : book.All())
				if (recipe.Result->Key() == key && number-- == 0) { if (!Holds(recipe)) m_All.push_back(&recipe); break; }
		}
	}
}
