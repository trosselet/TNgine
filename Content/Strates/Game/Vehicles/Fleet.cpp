#include "Fleet.h"

#include <algorithm>
#include <sstream>

#include <Game/World/World.h>

namespace Strates
{
	using glm::vec3;

	Vehicle* Fleet::Put(const std::string& key, const vec3& at, float yaw)
	{
		if (m_All.size() >= kMost) return nullptr;
		auto made = Vehicle::Make(key);
		if (!made) return nullptr;
		made->GetBody().Position = at;
		made->Yaw = yaw;
		m_All.push_back(std::move(made));
		return m_All.back().get();
	}

	void Fleet::Remove(const Vehicle& gone)
	{
		if (Driven == &gone) Driven = nullptr;
		std::erase_if(m_All, [&](const auto& one) { return one.get() == &gone; });
	}

	Vehicle* Fleet::Aimed(const vec3& eye, const vec3& direction, float reach) const
	{
		Vehicle* best = nullptr;
		const vec3 inverse = 1.0f / (direction + vec3(1e-6f));
		for (const auto& one : m_All)
		{
			if (one.get() == Driven) continue;
			const vec3 a = (one->GetBody().Low() - eye) * inverse, b = (one->GetBody().High() - eye) * inverse, low = glm::min(a, b), high = glm::max(a, b);
			const float in = std::max({ low.x, low.y, low.z, 0.0f }), out = std::min({ high.x, high.y, high.z });
			if (in <= out && in < reach) { reach = in; best = one.get(); }
		}
		return best;
	}

	float Fleet::Update(const World& world, const Steering& steering, float dt)
	{
		float turned = 0.0f;
		for (const auto& one : m_All)
		{
			if (!world.IsLoaded(BlockAt(one->GetBody().Position))) continue;   // it waits for the land
			const float turn = one->Update(world, one.get() == Driven ? &steering : nullptr, dt);
			if (one.get() == Driven) turned = turn;
		}
		// Lost under the world.
		std::erase_if(m_All, [&](const auto& one) { return one.get() != Driven && one->GetBody().Position.y < -20.0f; });
		return turned;
	}

	void Fleet::Shove(const Body& body, float dt)
	{
		const vec3 pace(body.Velocity.x, 0.0f, body.Velocity.z);
		if (glm::length(pace) < 0.5f) return;
		for (const auto& one : m_All)
			if (one.get() != Driven && glm::all(glm::lessThan(body.Low(), one->GetBody().High())) && glm::all(glm::greaterThan(body.High(), one->GetBody().Low()))) one->Nudge(pace * 2.5f * dt);
	}

	void Fleet::Build(const World& world, const vec3& eye, const VehicleTiles& tiles, std::vector<BodyPart>& out) const
	{
		for (const auto& one : m_All)
		{
			const vec3 at = one->GetBody().Position;
			if (glm::length(at - eye) > 64.0f) continue;
			const std::size_t first = out.size();
			one->Build(tiles, out);
			const std::uint8_t light = world.GetLight(BlockAt(at + vec3(0.0f, 0.9f, 0.0f)));
			for (std::size_t i = first; i < out.size(); ++i) { out[i].Sky = float(light >> 4) / 15.0f; out[i].Lamp = float(light & 15) / 15.0f; }
		}
	}

	std::string Fleet::Save() const
	{
		std::ostringstream out;
		for (const auto& one : m_All) { const vec3 at = one->GetBody().Position; out << one->Key() << ' ' << at.x << ' ' << at.y << ' ' << at.z << ' ' << one->Yaw << '|'; }
		return out.str();
	}

	void Fleet::Load(const std::string& text)
	{
		std::istringstream all(text);
		for (std::string one; std::getline(all, one, '|');)
		{
			std::istringstream in(one);
			std::string key;
			vec3 at;
			float yaw;
			if (in >> key >> at.x >> at.y >> at.z >> yaw) Put(key, at, yaw);
		}
	}
}
