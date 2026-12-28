#pragma once

#include <utility>

#include <Game/Base/Types.h>

namespace Strates
{
	// Where someone stands, for what it does to them.
	struct Surroundings
	{
		float Night = 0.0f;       // 0 day .. 1 night
		float Heat = 0.0f;        // climate, -1..1
		float Lamp = 0.0f;        // light of lamps and hearths there, 0..1
		bool Sheltered = false;   // no open sky
		bool InWater = false, HeadInWater = false;
		float Weather = 0.0f;     // warmth that what falls gives or takes, a second
	};

	// What keeps someone going. Nobody starves in Strates: they grow cold. Warmth goes at night, in the
	// frost and in water, comes back near a light and with food; vigour mends while one is warm.
	class Vitals
	{
	public:
		static constexpr float kFull = 100.0f;

		float Vigour() const { return m_Vigour; }
		float Warmth() const { return m_Warmth; }
		float Breath() const { return m_Breath; }
		float Hurting() const { return m_Hurting; }   // 1 just after a blow, then fades
		bool Fainted() const { return m_Vigour <= 0.0f; }

		void Update(const Surroundings& around, float dt);
		void Hurt(float amount);
		// Hurt by something that is over there: it pushes too.
		struct Push { float Harm = 0.0f; glm::vec3 From{ 0.0f }; };
		void Blow(const glm::vec3& from, float amount);
		// The shield held up now, and what it took since last asked, once.
		struct Cover { float Share = 0.0f; bool Fresh = false; glm::vec3 At{ 0.0f }, Ahead{ 0.0f, 0.0f, -1.0f }; };
		struct Catch { float Harm = 0.0f; glm::vec3 From{ 0.0f }; bool Parried = false; };
		Cover Shield;
		Catch TakeCaught() { return std::exchange(m_Caught, {}); }
		Push TakePush() { return std::exchange(m_Push, {}); }   // the hardest since last asked, once
		void Chill(float amount) { m_Warmth = glm::clamp(m_Warmth - amount * Fierce * (1.0f - Insulation), 0.0f, kFull); }
		// Gives some of its warmth away. False, and nothing changes, when there is too little.
		bool Spend(float warmth) { if (m_Warmth < warmth + 5.0f) return false; m_Warmth -= warmth; return true; }
		void Feed(float warmth, float vigour);
		void Breathe(float amount) { m_Breath = glm::min(kFull, m_Breath + amount); }
		void Land(float speed);                       // touches the ground at this speed
		void Wake() { m_Vigour = kFull; m_Warmth = 70.0f; m_Breath = kFull; m_Hurting = 0.0f; }
		void Restore(float vigour, float warmth) { m_Vigour = glm::clamp(vigour, 1.0f, kFull); m_Warmth = glm::clamp(warmth, 0.0f, kFull); }

		static float WarmthRate(const Surroundings& around);   // a second

		float Warding = 0.0f, Insulation = 0.0f;   // shares of blows and of lost warmth that are not felt
		float Fierce = 1.0f;                       // how hard whoever strikes now does it (Elite)
		float Lungs = 0.0f, Ballast = 0.0f;        // the same, of breath and of falls

	private:
		float m_Vigour = kFull, m_Warmth = kFull, m_Breath = kFull, m_Hurting = 0.0f;
		Push m_Push;
		Catch m_Caught;
	};
}
