#pragma once

#include "Vehicle.h"

namespace Strates
{
	// The vehicles of a world, and who sits in one.
	class Fleet
	{
	public:
		static constexpr std::size_t kMost = 48;

		// Null when there are too many, or when `key` is no vehicle.
		Vehicle* Put(const std::string& key, const glm::vec3& at, float yaw);
		void Remove(const Vehicle& gone);
		Vehicle* Aimed(const glm::vec3& eye, const glm::vec3& direction, float reach) const;
		// Moves them all; how much the one that is driven turned.
		float Update(const World& world, const Steering& steering, float dt);
		// Someone on foot, there and at that speed, pushes those it walks into.
		void Shove(const Body& body, float dt);
		void Build(const World& world, const glm::vec3& eye, const VehicleTiles& tiles, std::vector<BodyPart>& out) const;

		Vehicle* Driven = nullptr;
		std::size_t Count() const { return m_All.size(); }

		std::string Save() const;                   // "key x y z yaw|..."
		void Load(const std::string& text);

	private:
		std::vector<std::unique_ptr<Vehicle>> m_All;
	};
}
