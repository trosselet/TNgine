#include "Burden.h"

#include <sstream>
#include <utility>

namespace Strates
{
	void Burden::Lift(const Item& what, Inventory& kept)
	{
		m_What = &what;
		m_Kept = std::exchange(kept, Inventory());
	}

	bool Burden::PutDown(UseContext& context, const std::function<Inventory&(const glm::ivec3&)>& kept)
	{
		if (!m_What || !m_What->Use(context)) return false;
		kept(context.BuiltAt) = std::exchange(m_Kept, Inventory());
		m_What = nullptr;
		return true;
	}

	std::string Burden::Save() const { return m_What ? m_What->Key() + " " + m_Kept.Save() : "-"; }

	void Burden::Load(const std::string& text, const ItemRegistry& items)
	{
		std::istringstream in(text);
		std::string key, kept;
		in >> key >> kept;
		m_Kept = Inventory();
		m_What = dynamic_cast<const BlockItem*>(items.Find(key));
		if (m_What) m_Kept.Load(kept, items);
	}
}
