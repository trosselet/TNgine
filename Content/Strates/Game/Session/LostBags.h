#pragma once

#include <functional>
#include <string>
#include <vector>

#include <Game/Items/Inventory.h>
#include <Game/Render/BodyPart.h>

namespace Strates
{
	class World;

	// What was lost by fainting waits where it was, until one walks up to it.
	class LostBags
	{
	public:
		static constexpr std::size_t kMost = 6;      // in one world; the oldest one goes
		static constexpr float kReach = 1.7f;        // blocks

		struct Bag { glm::vec3 At{ 0.0f }; std::vector<ItemStack> What; };

		// Half of each stack of the bag, not of the belt, goes in a bag left there. False: there was nothing to lose.
		bool Leave(const glm::vec3& at, Inventory& from);
		enum class Found { Nothing, Some, All };     // Some: there was no room for the rest
		Found Collect(const glm::vec3& by, Inventory& to);
		const std::vector<Bag>& All() const { return m_All; }

		void Build(const World& world, const glm::vec3& eye, std::uint16_t cloth, float time, std::vector<BodyPart>& out) const;

		std::string Save() const;
		void Load(const std::string& text, const ItemRegistry& items);

	private:
		std::vector<Bag> m_All;
	};
}
