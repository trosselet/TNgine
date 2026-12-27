#include "Vehicle.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/FluidBlock.h>
#include <Game/Blocks/MachineBlocks.h>
#include <Game/Blocks/RailBlock.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	namespace
	{
		constexpr float kGravity = 24.0f;
		float Ease(float from, float to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }
		float Turned(float from, float to, float rate, float dt) { return from + std::remainder(to - from, 6.2831853f) * (1.0f - std::exp(-rate * dt)); }
		vec3 Level(const vec3& v) { return { v.x, 0.0f, v.z }; }
	}

	std::unique_ptr<Vehicle> Vehicle::Make(const std::string& key)
	{
		if (key == "bateau") return std::make_unique<Boat>(key);
		if (key == "wagonnet") return std::make_unique<Cart>(key);
		return nullptr;
	}

	vec3 Vehicle::Ahead() const { return { -std::sin(Yaw), 0.0f, -std::cos(Yaw) }; }

	BodyPart Vehicle::Part(std::uint16_t tile, const vec3& at, const vec3& half, const vec3& color, float pitch) const
	{
		const float c = std::cos(Yaw), s = std::sin(Yaw), cp = std::cos(pitch), sp = std::sin(pitch);
		const glm::mat3 yaw(c, 0.0f, -s, 0.0f, 1.0f, 0.0f, s, 0.0f, c), lean(1.0f, 0.0f, 0.0f, 0.0f, cp, sp, 0.0f, -sp, cp);
		BodyPart part;
		part.Turn = yaw * lean;
		part.Center = m_Body.Position + part.Turn * at;
		part.Half = half;
		part.Tile = tile;
		part.Color = color;
		return part;
	}

	// ---- The boat ----
	Boat::Boat(std::string key) : Vehicle(std::move(key))
	{
		m_Body.Width = 1.2f;
		m_Body.Height = 0.6f;
	}

	float Boat::Update(const World& world, const Steering* driver, float dt)
	{
		const vec3 at = m_Body.Position;
		// The top of the water it is in.
		float surface = -1e6f;
		for (int y = int(std::floor(at.y + 0.9f)); y >= int(std::floor(at.y - 0.3f)); --y)
		{
			const ivec3 cell(int(std::floor(at.x)), y, int(std::floor(at.z)));
			if (!world.TraitsAt(cell).Fluid) continue;
			surface = world.TraitsAt(cell + ivec3(0, 1, 0)).Fluid ? float(y + 1) : float(y) + FluidBlock::Level(world.GetMeta(cell));
			break;
		}
		constexpr float kDraught = 0.16f;
		const bool afloat = surface - kDraught > at.y - 0.12f;
		const bool ice = !afloat && world.BlockAt(BlockAt(at - vec3(0.0f, 0.1f, 0.0f))).Key() == "glace";

		const float stroke = driver ? driver->Walk.y : 0.0f, turning = driver ? -driver->Walk.x : 0.0f;
		m_Turning = Ease(m_Turning, turning * (afloat || ice ? 1.9f : 0.7f), 4.0f, dt);
		const float turned = m_Turning * dt;
		Yaw = std::remainder(Yaw + turned, 6.2831853f);

		vec3& velocity = m_Body.Velocity;
		const vec3 ahead = Ahead();
		float along = glm::dot(Level(velocity), ahead);
		vec3 aside = Level(velocity) - ahead * along;
		const float fastest = afloat ? 9.0f : ice ? 14.0f : 1.0f;
		const float wanted = stroke * (stroke < 0.0f ? 0.4f : 1.0f) * fastest;
		along = Ease(along, wanted, stroke != 0.0f ? (afloat ? 0.9f : ice ? 0.7f : 5.0f) : (afloat ? 0.6f : ice ? 0.15f : 8.0f), dt);
		aside *= std::exp(-(ice ? 0.9f : 3.0f) * dt);   // the keel
		velocity = ahead * along + aside + vec3(0.0f, velocity.y, 0.0f);
		if (afloat)
		{
			velocity.y = std::clamp((surface - kDraught - at.y) * 6.0f, -3.0f, 3.0f);
			velocity += FluidBlock::Current(world, BlockAt(at)) * 6.0f * dt;
		}
		else velocity.y = std::max(velocity.y - kGravity * dt, -40.0f);
		m_Body.Move(world, dt);
		m_Body.TakeClimbed();
		m_Stroke += (std::abs(stroke) + 0.6f * std::abs(turning)) * 4.0f * dt;
		return turned;
	}

	void Boat::Build(const VehicleTiles& tiles, std::vector<BodyPart>& out) const
	{
		const std::uint16_t wood = tiles.Wood, plain = tiles.Plain;
		const vec3 hull(1.0f, 0.92f, 0.88f), rim(0.36f, 0.62f, 0.66f);
		// Shells of planks, one within the other: narrow below, wide above.
		out.push_back(Part(wood, { 0.0f, 0.15f, 0.0f }, { 0.36f, 0.06f, 0.72f }, hull * 0.85f));
		for (const float side : { -1.0f, 1.0f })
		{
			out.push_back(Part(wood, { side * 0.44f, 0.20f, 0.0f }, { 0.08f, 0.12f, 0.78f }, hull));
			out.push_back(Part(plain, { side * 0.54f, 0.36f, 0.0f }, { 0.06f, 0.06f, 0.86f }, rim));
			out.push_back(Part(wood, { 0.0f, 0.22f, side * 0.80f }, { 0.36f, 0.14f, 0.08f }, hull));
			out.push_back(Part(plain, { 0.0f, 0.42f, side * 0.92f }, { 0.48f, 0.06f, 0.07f }, rim));
			// The oars: forward out of the water, back in it.
			const float swing = 0.55f * std::sin(m_Stroke), dip = -0.10f - 0.10f * std::cos(m_Stroke);
			BodyPart oar = Part(wood, { side * 0.95f, 0.42f + dip * 0.5f, swing * 0.45f }, { 0.48f, 0.03f, 0.03f }, hull * 0.8f);
			const float across = side * -dip * 1.6f, sweep = side * swing;
			const glm::mat3 lean(std::cos(across), std::sin(across), 0.0f, -std::sin(across), std::cos(across), 0.0f, 0.0f, 0.0f, 1.0f), turn(std::cos(sweep), 0.0f, -std::sin(sweep), 0.0f, 1.0f, 0.0f, std::sin(sweep), 0.0f, std::cos(sweep));
			oar.Turn = oar.Turn * turn * lean;
			out.push_back(oar);
			oar.Center += oar.Turn * vec3(side * 0.56f, 0.0f, 0.0f);
			oar.Half = { 0.15f, 0.025f, 0.09f };
			oar.Tile = plain;
			oar.Color = rim;
			out.push_back(oar);
		}
		out.push_back(Part(wood, { 0.0f, 0.24f, 0.22f }, { 0.38f, 0.03f, 0.12f }, hull * 0.75f));   // the bench
	}

	// ---- The cart ----
	Cart::Cart(std::string key) : Vehicle(std::move(key))
	{
		m_Body.Width = 0.9f;
		m_Body.Height = 0.8f;
	}

	vec3 Cart::Edge(const World& world, int side) const
	{
		if (side < 0) return vec3(0.0f);
		const auto next = RailBlock::Next(world, m_Cell, side);
		return 0.5f * vec3(WayOf(std::uint8_t(side))) + vec3(0.0f, next && next->y > m_Cell.y ? 1.0f : 0.0f, 0.0f);
	}

	Cart::Point Cart::Where(const World& world) const
	{
		const vec3 middle = vec3(m_Cell) + vec3(0.5f, 0.1875f, 0.5f), in = Edge(world, m_From), out = Edge(world, m_To);
		const float first = glm::length(in), second = glm::length(out);
		if (m_Along < first) return { middle + in * (1.0f - m_Along / first), -in / first };
		if (second > 0.0f) return { middle + out * std::min(1.0f, (m_Along - first) / second), out / second };
		return { middle, first > 0.0f ? -in / first : Ahead() };
	}

	int Cart::Choose(const World& world, const vec3* looks) const
	{
		int best = -1;
		float most = -1e9f;
		for (int side = 0; side < 4; ++side)
		{
			if (side == m_From || !RailBlock::Next(world, m_Cell, side)) continue;
			// Straight on, unless whoever sits there looks elsewhere.
			const float worth = (m_From >= 0 && side == (m_From ^ 1) ? 0.4f : 0.0f) + (looks ? glm::dot(*looks, vec3(WayOf(std::uint8_t(side)))) : 0.0f);
			if (worth > most) { most = worth; best = side; }
		}
		return best;
	}

	void Cart::Settle(const World& world, const ivec3& cell)
	{
		m_OnRail = true;
		m_Cell = cell;
		m_From = -1;
		const vec3 ahead = Ahead();
		m_To = Choose(world, &ahead);
		m_Along = 0.0f;
		m_Speed = m_To >= 0 ? std::max(0.0f, glm::dot(m_Body.Velocity, vec3(WayOf(std::uint8_t(m_To))))) : 0.0f;
	}

	void Cart::TurnBack()
	{
		std::swap(m_From, m_To);
		m_Speed = -m_Speed;
	}

	float Cart::Update(const World& world, const Steering* driver, float dt)
	{
		if (m_OnRail && !RailBlock::IsRail(world, m_Cell)) { m_OnRail = false; m_Body.Velocity = Ahead() * m_Speed; }
		if (!m_OnRail)
		{
			vec3& velocity = m_Body.Velocity;
			const float drag = std::exp(-(m_Body.OnGround() ? 5.0f : 0.2f) * dt);
			velocity = { velocity.x * drag, std::max(velocity.y - kGravity * dt, -40.0f), velocity.z * drag };
			m_Body.Move(world, dt);
			m_Body.TakeClimbed();
			m_Pitch = Ease(m_Pitch, 0.0f, 10.0f, dt);
			const ivec3 cell = BlockAt(m_Body.Position + vec3(0.0f, 0.05f, 0.0f));
			if (RailBlock::IsRail(world, cell)) Settle(world, cell);
			return 0.0f;
		}

		// Standing at the end of a track that goes on now.
		const vec3 looks = driver ? driver->Looks : vec3(0.0f);
		if (m_To < 0 && std::abs(m_Speed) < 0.01f && m_Along >= Length(world) - 0.01f) { m_To = Choose(world, driver ? &looks : nullptr); if (m_From < 0 && m_To < 0) m_Along = 0.0f; }

		const Point here = Where(world);
		bool against = false;                                                   // whoever sits there wants to go back
		const auto* rail = dynamic_cast<const RailBlock*>(&world.BlockAt(m_Cell));
		m_Speed -= 11.0f * here.Way.y * dt;                                    // the slope
		if (driver && driver->Walk.y != 0.0f)
		{
			const float along = glm::dot(looks, Level(here.Way)) * driver->Walk.y;
			against = m_Speed * along <= 0.0f && std::abs(along) > 0.15f;
			if (std::abs(along) > 0.15f && (m_Speed * along < 0.0f || std::abs(m_Speed) < kPushed)) m_Speed += (along > 0.0f ? 1.0f : -1.0f) * (here.Way.y != 0.0f ? 16.0f : 7.0f) * dt;
		}
		if (rail->Pushes())
		{
			if (MachineBlock::Stopped(world, m_Cell)) m_Speed = Ease(m_Speed, 0.0f, 9.0f, dt);
			else if (!against) m_Speed += (m_Speed < 0.0f ? -1.0f : 1.0f) * (here.Way.y != 0.0f ? 22.0f : 12.0f) * dt;
		}
		m_Speed = std::clamp(m_Speed * std::exp(-0.25f * dt), -kFastest, kFastest);
		if (std::abs(m_Speed) < 0.05f && here.Way.y == 0.0f && !rail->Pushes()) m_Speed = 0.0f;

		if (m_Speed < 0.0f) { m_Along = Length(world) - m_Along; TurnBack(); }
		float left = m_Speed * dt;
		for (int cells = 0; left > 0.0f && cells < 8; ++cells)
		{
			const float room = Length(world) - m_Along;
			if (left < room) { m_Along += left; break; }
			left -= std::max(room, 0.0f);
			const auto next = m_To >= 0 ? RailBlock::Next(world, m_Cell, m_To) : std::nullopt;
			if (!next || !world.IsLoaded(*next)) { m_Along = Length(world); m_Speed = 0.0f; break; }
			m_Cell = *next;
			m_From = m_To ^ 1;
			m_To = Choose(world, driver ? &looks : nullptr);
			m_Along = 0.0f;
		}

		const Point now = Where(world);
		m_Body.Position = now.At;
		m_Body.Velocity = now.Way * m_Speed;
		// Its front stays its front when it goes backwards.
		const vec3 flat = Level(now.Way);
		if (glm::length(flat) > 0.1f)
		{
			const float side = glm::dot(flat, Ahead()) >= -0.05f ? 1.0f : -1.0f;
			Yaw = Turned(Yaw, std::atan2(-flat.x * side, -flat.z * side), 12.0f, dt);
			m_Pitch = Ease(m_Pitch, std::asin(glm::clamp(now.Way.y * side, -1.0f, 1.0f)), 12.0f, dt);
		}
		return 0.0f;   // one looks where one likes
	}

	void Cart::Nudge(const vec3& push)
	{
		if (!m_OnRail) { m_Body.Velocity += push; return; }
		const vec3 out = m_To >= 0 ? vec3(WayOf(std::uint8_t(m_To))) : m_From >= 0 ? -vec3(WayOf(std::uint8_t(m_From))) : vec3(0.0f);
		m_Speed += glm::dot(push, out);
	}

	void Cart::Build(const VehicleTiles& tiles, std::vector<BodyPart>& out) const
	{
		const std::uint16_t metal = tiles.Metal, plain = tiles.Plain;
		const vec3 body(1.0f), rim(0.90f, 0.62f, 0.38f), dark(0.24f, 0.20f, 0.30f);
		const auto add = [&](std::uint16_t tile, const vec3& at, const vec3& half, const vec3& color) { out.push_back(Part(tile, at, half, color, m_Pitch)); };
		// It straddles the bar: a wheel lying down on each side, a tub above.
		add(metal, { 0.0f, 0.18f, 0.0f }, { 0.36f, 0.05f, 0.44f }, body * 0.8f);
		for (const float side : { -1.0f, 1.0f })
		{
			for (const float end : { -0.26f, 0.26f }) add(plain, { side * 0.21f, 0.05f, end }, { 0.07f, 0.09f, 0.13f }, dark);
			add(metal, { side * 0.38f, 0.42f, 0.0f }, { 0.05f, 0.20f, 0.46f }, body);
			add(metal, { 0.0f, 0.42f, side * 0.48f }, { 0.33f, 0.20f, 0.05f }, body);
			add(plain, { side * 0.40f, 0.65f, 0.0f }, { 0.07f, 0.035f, 0.55f }, rim);
			add(plain, { 0.0f, 0.65f, side * 0.50f }, { 0.33f, 0.035f, 0.07f }, rim);
		}
	}
}
