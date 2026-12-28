#include "HandView.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Items/Inventory.h>
#include <Game/Player/Player.h>
#include <Game/World/World.h>

namespace Strates
{
	using glm::vec2, glm::vec3;

	namespace
	{
		constexpr int kFine = 16;   // pixels of the picture that is cut

		glm::mat3 Turned(float angle, const vec3& axis) { return glm::mat3(glm::rotate(glm::mat4(1.0f), angle, axis)); }
	}

	HandView::HandView(TileSet& tiles) : m_Plain(tiles.Index("lueur")), m_Skin(tiles.Index("peau")) {}

	std::vector<HandView::Piece> HandView::Cut(const std::vector<Pixel>& picture, int size)
	{
		const auto color = [&](int x, int y) { const Pixel& p = picture[std::size_t(y * size + x)]; return vec3(p.R, p.G, p.B) / 255.0f; };
		std::vector<Piece> pieces;
		// The more boxes it would take, the closer colours count as one.
		for (float same = 0.10f; ; same += 0.12f)
		{
			pieces.clear();
			std::vector<bool> done(picture.size());
			const auto fits = [&](int x, int y, const vec3& first) { const std::size_t i = std::size_t(y * size + x); return !done[i] && picture[i].A > 127 && glm::length(color(x, y) - first) < same; };
			for (int y = 0; y < size; ++y)
				for (int x = 0; x < size; ++x)
				{
					if (done[std::size_t(y * size + x)] || picture[std::size_t(y * size + x)].A <= 127) continue;
					const vec3 first = color(x, y);
					int right = x + 1, down = y + 1;
					while (right < size && fits(right, y, first)) ++right;
					const auto row = [&](int at) { for (int i = x; i < right; ++i) if (!fits(i, at, first)) return false; return true; };
					while (down < size && row(down)) ++down;
					for (int j = y; j < down; ++j) for (int i = x; i < right; ++i) done[std::size_t(j * size + i)] = true;
					pieces.push_back({ vec2(float(x), float(size - down)) / float(size) - 0.5f, vec2(float(right), float(size - y)) / float(size) - 0.5f, first });
				}
			if (pieces.size() <= kMostPieces || same > 2.0f) break;
		}
		if (pieces.size() > kMostPieces) pieces.resize(kMostPieces);
		return pieces;
	}

	std::vector<HandView::Piece> HandView::Shape(const Item& item, const TileSet& tiles)
	{
		// Painted large then sampled, without the dark line that surrounds the pictures.
		constexpr int kStep = 4, kLarge = kFine * kStep;
		const std::vector<Pixel> large = item.Picture(tiles, kLarge);
		std::vector<Pixel> small(std::size_t(kFine * kFine), Pixel{ 0, 0, 0, 0 });
		for (int y = 0; y < kFine; ++y)
			for (int x = 0; x < kFine; ++x)
			{
				int seen = 0;
				for (int i = 0; i < kStep * kStep; ++i)
				{
					const Pixel& pixel = large[std::size_t((y * kStep + (i / kStep + 2) % kStep) * kLarge + x * kStep + (i + 2) % kStep)];
					if (pixel.A <= 127 || int(pixel.R) + pixel.G + pixel.B < 115) continue;
					if (seen++ == 0) small[std::size_t(y * kFine + x)] = pixel;   // the nearest to the middle
				}
				if (seen < 5) small[std::size_t(y * kFine + x)].A = 0;
			}
		std::vector<Piece> pieces = Cut(small, kFine);
		return pieces.empty() ? Cut(item.Picture(tiles, kFine), kFine) : pieces;
	}

	void HandView::Update(const Player& player, bool strikes, bool uses, float dt)
	{
		const Item* held = player.Bag().Held().Empty() ? nullptr : player.Bag().Held().What;
		if (held != m_Held)
		{
			if ((m_Up -= dt * 9.0f) <= 0.0f) { m_Up = 0.0f; m_Held = held; }
		}
		else m_Up = std::min(1.0f, m_Up + dt * 6.0f);
		if (const Item* raised = player.Raised()) { m_Shield = raised; m_Raised = std::min(1.0f, m_Raised + dt * 9.0f); }
		else m_Raised = std::max(0.0f, m_Raised - dt * 7.0f);
		m_Slow = m_Held ? glm::clamp(m_Held->Rest() * 0.66f, 0.15f, 0.60f) : 0.30f;
		m_Thrust = m_Held && m_Held->Reach() > 5.0f ? 1.0f : 0.0f;
		m_Swing = std::min(1.0f, m_Swing + dt / m_Slow);
		m_Push = std::min(1.0f, m_Push + dt / 0.22f);
		if (strikes && m_Swing >= 1.0f) m_Swing = 0.0f;
		if (uses) m_Push = 0.0f;
		const vec3& velocity = player.GetBody().Velocity;
		const float pace = player.GetBody().OnGround() ? glm::length(vec2(velocity.x, velocity.z)) : 0.0f, soft = 1.0f - std::exp(-8.0f * dt);
		m_Walk = std::fmod(m_Walk + pace * dt * 1.5f, 6.2831853f);
		m_Sway += (std::min(1.0f, pace / 5.0f) - m_Sway) * soft;
		m_Fall += (glm::clamp(velocity.y * 0.0035f, -0.04f, 0.03f) - m_Fall) * soft;
	}

	void HandView::Build(const World& world, const Player& player, const TileSet& tiles, std::vector<BodyPart>& out)
	{
		// All in the space of the view: x right, y up, z towards the eye. Kept nearer than any wall can be.
		const vec3 ahead = player.Forward(), right(std::cos(player.Yaw), 0.0f, -std::sin(player.Yaw));
		const glm::mat3 view(right, glm::cross(right, ahead), -ahead);
		const std::uint8_t light = world.GetLight(BlockAt(player.Eye()));

		const float swing = std::sin(m_Swing * 3.14159f), wind = std::sin(m_Swing * 6.2831853f), push = std::sin(m_Push * 3.14159f), drawn = player.Drawn();
		vec3 at(0.170f, -0.108f, -0.245f);
		at += vec3(std::sin(m_Walk) * 0.007f, -std::abs(std::cos(m_Walk)) * 0.007f, 0.0f) * m_Sway;
		at += glm::mix(vec3(-0.075f * swing, 0.030f * wind, -0.030f * swing), vec3(-0.060f * swing, 0.035f * swing, -0.130f * swing), m_Thrust) + vec3(-0.02f, 0.015f, -0.035f) * push;
		at += vec3(-0.045f * drawn, 0.035f * drawn + (drawn >= 1.0f ? 0.0015f * std::sin(m_Walk + float(m_Sway) + player.Yaw * 90.0f) : 0.0f), 0.03f * drawn);
		at.y -= 0.20f * (1.0f - m_Up) * (1.0f - m_Up) + m_Fall;
		const glm::mat3 lean = Turned(-(m_Thrust > 0.0f ? 0.12f : 0.85f) * swing - 0.25f * push, vec3(1, 0, 0)) * Turned((m_Thrust > 0.0f ? 0.10f : 0.45f) * swing, vec3(0, 1, 0));

		const auto add = [&](const vec3& center, const vec3& half, const glm::mat3& turn, const vec3& color, std::uint16_t tile, float glow, bool whole)
		{
			BodyPart part;
			part.Center = player.Eye() + view * (at + lean * center);
			part.Half = half;
			part.Turn = view * lean * turn;
			part.Color = color;
			part.Tile = tile;
			part.Glow = glow;
			part.Whole = whole;
			part.Sky = float(light >> 4) / 15.0f;
			part.Lamp = float(light & 15) / 15.0f;
			out.push_back(part);
		};

		// The arm comes from below, on the right.
		const glm::mat3 arm = Turned(-0.42f, vec3(0, 1, 0)) * Turned(0.55f, vec3(1, 0, 0));
		const vec3 fist = m_Held ? vec3(0.020f, -0.045f, 0.030f) : vec3(-0.010f, 0.000f, 0.010f);
		const auto along = [&](float back) { return fist + arm * vec3(0.0f, 0.0f, back); };
		add(along(0.0f), { 0.021f, 0.021f, 0.026f }, arm, { 0.93f, 0.72f, 0.62f }, m_Skin, 0.0f, false);
		add(along(0.075f), { 0.026f, 0.026f, 0.052f }, arm, { 0.58f, 0.46f, 0.70f }, m_Skin, 0.0f, false);
		if (m_Shield && m_Raised > 0.0f)
		{
			auto shape = m_Cut.find(m_Shield);
			if (shape == m_Cut.end()) shape = m_Cut.emplace(m_Shield, Shape(*m_Shield, tiles)).first;
			const glm::mat3 turn = Turned(0.30f, vec3(0, 1, 0)) * Turned(-0.12f, vec3(1, 0, 0));
			const vec3 middle = vec3(-0.085f, -0.075f - 0.24f * (1.0f - m_Raised) * (1.0f - m_Raised), -0.250f) - at;
			for (const Piece& piece : shape->second)
			{
				const vec2 center = (piece.Low + piece.High) * 0.5f, half = (piece.High - piece.Low) * 0.5f;
				add(middle + turn * vec3(center * 0.19f, 0.0f), vec3(half, 0.45f / float(kFine)) * 0.19f, turn, piece.Color, m_Plain, 0.0f, false);
			}
			if (m_Held == m_Shield) return;   // it is that one, no other
		}
		if (!m_Held) return;

		if (const auto* built = dynamic_cast<const BlockItem*>(m_Held); built && built->Builds().Traits().FullCube)
		{
			const BlockTraits& traits = built->Builds().Traits();
			const glm::mat3 turn = Turned(0.62f, vec3(0, 1, 0));
			const float glow = traits.LightEmitted > 0 ? 0.35f + 0.04f * float(traits.LightEmitted) : 0.0f;
			constexpr float kHalf = 0.036f;
			const vec3 center(-0.008f, 0.012f, -0.01f);
			add(center, vec3(kHalf), turn, vec3(1.0f), traits.Tiles[0], glow, true);
			add(center + vec3(0.0f, kHalf, 0.0f), { kHalf * 1.002f, 0.0006f, kHalf * 1.002f }, turn, vec3(1.0f), traits.Tiles[std::size_t(Face::Up)], glow, true);
			return;
		}

		auto cut = m_Cut.find(m_Held);
		if (cut == m_Cut.end()) cut = m_Cut.emplace(m_Held, Shape(*m_Held, tiles)).first;
		// Tools go along the look, held by the foot of their picture; the rest faces who holds it.
		const bool tool = m_Held->Lifetime() > 0 && m_Held->Guards() <= 0.0f;
		const glm::mat3 turn = tool ? Turned(2.05f, vec3(0, 1, 0)) * Turned(-0.20f, vec3(0, 0, 1)) : Turned(0.40f, vec3(0, 1, 0)) * Turned(-0.15f, vec3(1, 0, 0));
		const float size = tool ? 0.205f : 0.125f;
		const vec3 grip = tool ? vec3(0.30f, 0.26f, 0.0f) : vec3(0.0f, 0.34f, 0.0f);   // of the picture, from the fist
		for (const Piece& piece : cut->second)
		{
			const vec2 middle = (piece.Low + piece.High) * 0.5f, half = (piece.High - piece.Low) * 0.5f;
			add(fist + turn * ((vec3(middle, 0.0f) + grip) * size), vec3(half, 0.5f / float(kFine)) * size, turn, piece.Color, m_Plain, 0.0f, false);
		}
	}
}
