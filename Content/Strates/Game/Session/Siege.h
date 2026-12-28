#pragma once

#include <functional>
#include <string>

#include <Game/Base/Noise.h>
#include <Game/Player/Vitals.h>
#include <Game/Sound/Sounds.h>

namespace Strates
{
	class World;
	class Population;

	// A raid on a hamlet: three waves go for its hearth, or for who stands near them. Held when all are down
	// and the hearth still burns.
	class Siege
	{
	public:
		static constexpr int kWaves = 3;
		static constexpr float kNear = 30.0f, kLeft = 64.0f;   // how near the hearth one has to be to start it, and to give it up

		// What they are after: the hearth of a hamlet, or the sign of a house in a village.
		bool Begin(const glm::ivec3& at, const std::string& what = "hearth");
		void Update(const World& world, Population& creatures, const glm::vec3& player, float dt);
		void End(Population& creatures);   // they go away, nothing is won

		bool On() const { return m_On; }
		const std::string& What() const { return m_What; }
		int Wave() const { return m_Wave; }              // 1 to kWaves; 0 before the first
		int Left() const { return m_Left; }              // of this wave
		float Hearth() const { return m_Hearth.Vigour() / Vitals::kFull; }

		std::function<void(const std::string&)> Tells;
		std::function<void(Sound, const glm::vec3&)> Heard;
		std::function<void()> OnHeld;

	private:
		void Send(const World& world, Population& creatures);
		// A place on the ground around the hearth, that far. False when there is none that way.
		bool Around(const World& world, float far, float width, float height, glm::vec3& at);

		bool m_On = false;
		int m_Wave = 0, m_Left = 0;
		float m_Wait = 0.0f, m_Since = 0.0f;
		glm::ivec3 m_At{ 0 };
		std::string m_What;
		Vitals m_Hearth;   // hurt like someone
		Random m_Dice{ 911 };
	};
}
