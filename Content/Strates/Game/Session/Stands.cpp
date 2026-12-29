#include "Stands.h"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates::Stands
{
	using glm::ivec3;
	using glm::vec3;

	namespace
	{
		const ItemStack& On(const Inventory& stand)
		{
			for (int slot = 1; slot < stand.Slots(); ++slot) if (!stand.At(slot).Empty()) return stand.At(slot);
			return stand.At(0);
		}
	}

	const Item* Shown(const Inventory& stand) { return On(stand).Empty() ? nullptr : On(stand).What; }

	std::string Told(const Inventory& stand)
	{
		const Item* what = Shown(stand);
		return what ? what->Name() : "Right click with a thing in hand to show it";
	}

	Outcome Use(Inventory& stand, Inventory& bag)
	{
		ItemStack one = bag.Held();
		const ItemStack shown = On(stand);
		if (one.Empty() && shown.Empty()) return { false, Told(stand) };
		Inventory after = bag;
		if (!one.Empty()) { one.Count = 1; after.TakeOne(after.Selected()); }
		if (!after.Put(shown)) return { false, "The bag is full" };
		bag = after;
		stand = Inventory();
		stand.Put(one);
		return { true, Told(stand) };
	}

	void Build(const World& world, const Stores& stores, const vec3& eye, float time, const ItemModels& models, std::vector<BodyPart>& out)
	{
		struct Seen { float Far; ivec3 At; const Item* What; };
		static thread_local std::vector<Seen> seen;
		seen.clear();
		for (const auto& [where, kept] : stores)
		{
			const ivec3 at(where[0], where[1], where[2]);
			const float far = glm::length(vec3(at) + 0.5f - eye);
			if (far > kSeen || world.BlockAt(at).GetStation() != Station::Stand) continue;
			if (const Item* what = Shown(kept)) seen.push_back({ far, at, what });
		}
		std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.Far < b.Far; });

		constexpr float kSize = 0.62f, kTop = 0.6875f;
		std::size_t used = 0;
		for (const Seen& one : seen)
		{
			const float phase = float((one.At.x * 7 + one.At.z * 13) & 31) * 0.2f;   // not all together
			const vec3 middle = vec3(one.At) + vec3(0.5f, kTop + 0.5f * kSize + 0.05f + 0.025f * std::sin(time * 1.6f + phase), 0.5f);
			const glm::mat3 turn(glm::rotate(glm::mat4(1.0f), time * 0.7f + phase, vec3(0.0f, 1.0f, 0.0f)));
			const std::uint8_t light = world.GetLight(one.At + ivec3(0, 1, 0));
			const float sky = float(light >> 4) / 15.0f, lamp = float(light & 15) / 15.0f;
			const std::size_t pieces = models.Of(*one.What).Pieces.size();
			if (used + pieces > kPieces) { models.PlacePlate(*one.What, middle, turn, sky, lamp, out); continue; }
			used += pieces;
			models.Place(*one.What, middle, turn, kSize, sky, lamp, out);
		}
	}
}
