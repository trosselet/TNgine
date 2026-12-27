#pragma once

#include <functional>
#include <string>
#include <vector>

#include <Game/Base/Noise.h>
#include <Game/Render/BodyPart.h>
#include <Game/Sound/Sounds.h>

namespace Strates
{
	class World;

	// Where a line lies, for what bites there.
	struct Waters
	{
		bool Above = false;      // the Upper Fold
		bool Under = false;      // under the ground
		float Heat = 0.0f, Night = 0.0f;
	};

	// A line in the water: thrown, it floats; when the float goes under, one pulls.
	class Angling
	{
	public:
		static constexpr float kLongest = 18.0f, kBite = 1.2f;   // blocks; seconds to pull

		explicit Angling(std::uint32_t seed) : m_Dice(seed) {}

		std::function<void(Sound, const glm::vec3&)> Heard;

		bool IsOut() const { return m_Out; }
		bool Floats() const { return m_Out && m_Floating; }
		bool Bites() const { return m_Bite > 0.0f; }
		void Throw(const glm::vec3& from, const glm::vec3& forward);
		// Takes the line back. What it brings: an item, or nothing.
		std::string Pull(const Waters& where);
		void Cut() { m_Out = false; m_Bite = 0.0f; }
		void Update(const World& world, const glm::vec3& hand, float dt);
		void Build(const World& world, const glm::vec3& hand, std::uint16_t tile, std::vector<BodyPart>& out) const;

		static const char* Catch(const Waters& where, Random& dice);

	private:
		Random m_Dice;
		bool m_Out = false, m_Floating = false;
		glm::vec3 m_At{ 0.0f }, m_Velocity{ 0.0f };
		float m_Wait = 0.0f, m_Bite = 0.0f, m_Age = 0.0f;
	};
}
