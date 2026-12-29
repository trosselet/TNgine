#pragma once

#include <string>

#include <glm/glm.hpp>

namespace Strates
{
	class Item;

	// What the last blows on a Training Dummy were worth: the last one, and how much a second they make together.
	class Practice
	{
	public:
		static constexpr float kPause = 3.0f;   // seconds without a blow: the next one starts another count

		void Take(const glm::ivec3& at, const Item* with, float harm);   // another weapon starts another count
		void Update(float dt) { m_Quiet += dt; }

		int Blows() const { return m_Blows; }
		float Last() const { return m_Last; }
		float PerSecond() const;                 // 0 until there are two blows
		std::string Told(const glm::ivec3& at) const;

	private:
		glm::ivec3 m_At{ 0 };
		const Item* m_With = nullptr;            // null: bare hands
		int m_Blows = 0;
		float m_Last = 0.0f, m_Total = 0.0f, m_Lasted = 0.0f, m_Quiet = 0.0f;   // m_Lasted: from the first blow to the last
	};
}
