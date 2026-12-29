#pragma once

#include <string>
#include <vector>

#include <Game/Player/Body.h>
#include <Game/Render/BodyPart.h>

namespace Strates
{
	// The ropes from post to post in a world, and who slides along one: quickly on the way down, slowly up.
	class Ziplines
	{
	public:
		static constexpr float kLongest = 96.0f, kShortest = 4.0f;   // blocks
		static constexpr int kBlocksARope = 16;
		static constexpr std::size_t kMost = 64, kMostAPost = 4;
		static constexpr float kTall = 3.4f;                         // the rope over the foot of its post
		static constexpr float kHangs = 2.35f;                       // the feet under the rope

		enum class Refusal { None, Same, Short, Long, Already, Many, Blocked };
		enum class Going { No, On, Arrived, Blocked };

		static int RopesFor(const glm::ivec3& a, const glm::ivec3& b);
		// Whether a rope can go from one to the other, for someone like `body` to pass.
		Refusal Allows(const World& world, const glm::ivec3& a, const glm::ivec3& b, const Body& body) const;
		void Tie(const glm::ivec3& a, const glm::ivec3& b) { m_All.push_back({ a, b }); }
		// The post is gone, its ropes with it: how many come back.
		int Remove(const glm::ivec3& post);
		bool Has(const glm::ivec3& post) const;
		std::size_t Count() const { return m_All.size(); }

		// Takes the rope of that post that goes the most that way. False when it has none.
		bool Take(const glm::ivec3& post, const glm::vec3& toward);
		bool Riding() const { return m_Riding; }
		void LetGo() { m_Riding = false; }
		float Pace() const { return m_Riding ? m_Pace : 0.0f; }
		// Moves the one who rides.
		Going Update(const World& world, Body& body, float dt);
		// Where one who rides can be put down: by the post they left.
		glm::vec3 Start() const { return PointOf(m_From, m_To, kClear / glm::length(Span(m_From, m_To))) - glm::vec3(0.0f, kHangs, 0.0f); }

		void Build(const World& world, const glm::vec3& eye, std::uint16_t plain, std::uint16_t planks, std::vector<BodyPart>& out) const;

		std::string Save() const;
		void Load(const std::string& text);

	private:
		struct Rope { glm::ivec3 A, B; };
		static constexpr float kTucked = 0.6f;  // the legs go up to pass over an edge
		static bool Passes(const World& world, Body body, const glm::vec3& feet);
		static constexpr float kClear = 1.0f;   // from a post, where one hangs on and gets off
		static glm::vec3 Top(const glm::ivec3& post) { return glm::vec3(post) + glm::vec3(0.5f, kTall, 0.5f); }
		static glm::vec3 Span(const glm::ivec3& a, const glm::ivec3& b) { return glm::vec3(b - a); }
		// `t` from 0 to 1; a rope hangs a little in its middle.
		static glm::vec3 PointOf(const glm::ivec3& a, const glm::ivec3& b, float t);

		std::vector<Rope> m_All;
		glm::ivec3 m_From{ 0 }, m_To{ 0 };
		float m_Along = 0.0f, m_Pace = 0.0f;    // blocks from m_From, blocks a second
		bool m_Riding = false;
	};
}
