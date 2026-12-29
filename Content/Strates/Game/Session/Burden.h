#pragma once

#include <functional>
#include <string>

#include <Game/Items/Inventory.h>

namespace Strates
{
	struct UseContext;

	// A chest or a barrel one carries in both arms, with all it holds. The hands are good for nothing else meanwhile.
	class Burden
	{
	public:
		static constexpr float kPace = 0.72f;      // how fast one walks with it

		bool Any() const { return m_What != nullptr; }
		const Item* What() const { return m_What; }   // the block, as an item

		// `kept`: what it holds, which leaves with it.
		void Lift(const Item& what, Inventory& kept);
		// Builds it where the context aims. False: it does not stand there. `kept` then takes what it held.
		bool PutDown(UseContext& context, const std::function<Inventory&(const glm::ivec3&)>& kept);

		std::string Save() const;                  // "key contents", or "-"
		void Load(const std::string& text, const ItemRegistry& items);

	private:
		const Item* m_What = nullptr;
		Inventory m_Kept;
	};
}
