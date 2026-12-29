#include "Ziplines.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates
{
	using glm::ivec3, glm::vec3;

	vec3 Ziplines::PointOf(const ivec3& a, const ivec3& b, float t)
	{
		return glm::mix(Top(a), Top(b), t) - vec3(0.0f, 0.1f * glm::length(Span(a, b)) * t * (1.0f - t), 0.0f);
	}

	bool Ziplines::Passes(const World& world, Body body, const vec3& feet)
	{
		body.Height -= kTucked;
		return !body.Overlaps(world, feet + vec3(0.0f, kTucked, 0.0f));
	}

	int Ziplines::RopesFor(const ivec3& a, const ivec3& b) { return int(std::ceil(glm::length(Span(a, b)) / float(kBlocksARope))); }

	Ziplines::Refusal Ziplines::Allows(const World& world, const ivec3& a, const ivec3& b, const Body& body) const
	{
		if (a == b) return Refusal::Same;
		const vec3 span = Span(a, b);
		const float far = glm::length(span);
		if (glm::length(glm::vec2(span.x, span.z)) < kShortest) return Refusal::Short;
		if (far > kLongest) return Refusal::Long;
		std::size_t fromA = 0, fromB = 0;
		for (const Rope& rope : m_All)
		{
			if ((rope.A == a && rope.B == b) || (rope.A == b && rope.B == a)) return Refusal::Already;
			fromA += rope.A == a || rope.B == a;
			fromB += rope.A == b || rope.B == b;
		}
		if (m_All.size() >= kMost || fromA >= kMostAPost || fromB >= kMostAPost) return Refusal::Many;
		for (float along = kClear; along <= far - kClear; along += 0.4f)
			if (!Passes(world, body, PointOf(a, b, along / far) - vec3(0.0f, kHangs, 0.0f))) return Refusal::Blocked;
		return Refusal::None;
	}

	int Ziplines::Remove(const ivec3& post)
	{
		int back = 0;
		std::erase_if(m_All, [&](const Rope& rope)
		{
			if (rope.A != post && rope.B != post) return false;
			back += RopesFor(rope.A, rope.B);
			return true;
		});
		if (m_From == post || m_To == post) m_Riding = false;
		return back;
	}

	bool Ziplines::Has(const ivec3& post) const
	{
		return std::any_of(m_All.begin(), m_All.end(), [&](const Rope& rope) { return rope.A == post || rope.B == post; });
	}

	bool Ziplines::Take(const ivec3& post, const vec3& toward)
	{
		float best = -2.0f;
		for (const Rope& rope : m_All)
		{
			if (rope.A != post && rope.B != post) continue;
			const ivec3 other = rope.A == post ? rope.B : rope.A;
			const float facing = glm::dot(glm::normalize(Span(post, other)), toward);
			if (facing <= best) continue;
			best = facing;
			m_From = post;
			m_To = other;
		}
		if (best < -1.5f) return false;
		m_Along = kClear;
		m_Pace = 3.0f;
		return m_Riding = true;
	}

	Ziplines::Going Ziplines::Update(const World& world, Body& body, float dt)
	{
		constexpr float kSlowest = 5.0f, kFastest = 26.0f, kPull = 20.0f, kDrag = 0.022f;
		if (!m_Riding) return Going::No;
		const float far = glm::length(Span(m_From, m_To));
		const vec3 here = PointOf(m_From, m_To, m_Along / far), next = PointOf(m_From, m_To, std::min(1.0f, (m_Along + 0.5f) / far)), way = glm::normalize(next - here);
		m_Pace += (-way.y * kPull - kDrag * m_Pace * m_Pace) * dt;
		m_Pace = std::clamp(m_Pace, std::min(kSlowest, m_Pace + 12.0f * dt), kFastest);   // the pulley helps on the way up
		// Someone may have built across since.
		const float end = far - kClear, target = std::min(end, m_Along + m_Pace * dt);
		while (m_Along < target)
		{
			const float along = std::min(target, m_Along + 0.4f);
			const vec3 feet = PointOf(m_From, m_To, along / far) - vec3(0.0f, kHangs, 0.0f);
			if (!Passes(world, body, feet))
			{
				m_Riding = false;
				body.Velocity = vec3(0.0f);
				return Going::Blocked;
			}
			m_Along = along;
			body.Position = feet;
		}
		body.Velocity = way * m_Pace;
		if (m_Along < end) return Going::On;
		m_Riding = false;
		body.Velocity = vec3(way.x, 0.0f, way.z) * 2.0f;
		return Going::Arrived;
	}

	void Ziplines::Build(const World& world, const vec3& eye, std::uint16_t plain, std::uint16_t planks, std::vector<BodyPart>& out) const
	{
		constexpr float kSeen = 110.0f;
		constexpr std::size_t kMostSeen = 320;   // boxes
		const vec3 hemp(0.80f, 0.64f, 0.44f), wood(0.94f, 0.92f, 0.92f), iron(0.66f, 0.62f, 0.68f);
		const std::size_t before = out.size();
		const auto add = [&](const vec3& at, const vec3& half, const vec3& color, const glm::mat3& turn)
		{
			if (out.size() - before >= kMostSeen) return;
			const std::uint8_t light = world.GetLight(BlockAt(at));
			BodyPart part;
			part.Center = at;
			part.Half = half;
			part.Turn = turn;
			part.Color = color;
			part.Tile = &color == &wood ? planks : plain;
			part.Sky = float(light >> 4) / 15.0f;
			part.Lamp = float(light & 15) / 15.0f;
			out.push_back(part);
		};
		const auto mast = [&](const ivec3& post)
		{
			const vec3 foot = vec3(post) + vec3(0.5f, 0.0f, 0.5f);
			if (glm::length(foot - eye) > kSeen) return;
			add(foot + vec3(0.0f, 0.5f * (1.0f + kTall), 0.0f), { 0.09f, 0.5f * (kTall - 1.0f), 0.09f }, wood, glm::mat3(1.0f));
			add(foot + vec3(0.0f, kTall, 0.0f), { 0.14f, 0.09f, 0.14f }, iron, glm::mat3(1.0f));
		};
		for (std::size_t i = 0; i < m_All.size(); ++i)
		{
			const Rope& rope = m_All[i];
			const float far = glm::length(Span(rope.A, rope.B));
			const int pieces = std::clamp(int(far / 6.0f), 3, 12);
			for (int piece = 0; piece < pieces; ++piece)
			{
				const vec3 from = PointOf(rope.A, rope.B, float(piece) / float(pieces)), to = PointOf(rope.A, rope.B, float(piece + 1) / float(pieces)), middle = (from + to) * 0.5f;
				const float away = glm::length(middle - eye);
				if (away > kSeen) continue;
				const float thick = std::max(0.03f, away * 0.0011f);   // never thinner than a pixel
				add(middle, { thick, thick, glm::length(to - from) * 0.5f + 0.02f }, hemp, glm::mat3(glm::inverse(glm::lookAt(vec3(0.0f), to - from, vec3(0.0f, 1.0f, 0.0f)))));
			}
			// Each post once, whatever the number of its ropes.
			const auto once = [&](const ivec3& post) { for (std::size_t k = 0; k < i; ++k) if (m_All[k].A == post || m_All[k].B == post) return; mast(post); };
			once(rope.A);
			once(rope.B);
		}
		if (!m_Riding) return;
		const float far = glm::length(Span(m_From, m_To));
		const vec3 at = PointOf(m_From, m_To, m_Along / far), way = PointOf(m_From, m_To, std::min(1.0f, (m_Along + 0.5f) / far)) - at;
		const glm::mat3 turn(glm::inverse(glm::lookAt(vec3(0.0f), way + vec3(1e-4f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f))));
		add(at, { 0.07f, 0.09f, 0.16f }, iron, turn);
		add(at - vec3(0.0f, 0.26f, 0.0f), { 0.025f, 0.20f, 0.025f }, iron, turn);
		add(at - vec3(0.0f, 0.46f, 0.0f), { 0.26f, 0.035f, 0.035f }, wood, turn);
	}

	std::string Ziplines::Save() const
	{
		std::ostringstream out;
		for (const Rope& rope : m_All) out << rope.A.x << ' ' << rope.A.y << ' ' << rope.A.z << ' ' << rope.B.x << ' ' << rope.B.y << ' ' << rope.B.z << ' ';
		return out.str();
	}

	void Ziplines::Load(const std::string& text)
	{
		m_All.clear();
		m_Riding = false;
		std::istringstream in(text);
		for (Rope rope; m_All.size() < kMost && in >> rope.A.x >> rope.A.y >> rope.A.z >> rope.B.x >> rope.B.y >> rope.B.z;) if (rope.A != rope.B) m_All.push_back(rope);
	}
}
