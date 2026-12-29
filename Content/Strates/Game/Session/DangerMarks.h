#pragma once

#include <vector>

#include <Game/Creatures/Population.h>

namespace Strates
{
	// Shows on the ground around where hostile creatures can come: red now, yellow only at night. The ground is looked
	// at a strip a frame, so that it costs next to nothing.
	class DangerMarks
	{
	public:
		static constexpr int kAround = 12, kAbove = 5, kBelow = 7;   // blocks looked at, from the feet
		static constexpr std::size_t kMost = 420;

		struct Mark { glm::ivec3 At; Population::Danger What; };

		bool Shown() const { return m_Shown; }
		void Show(bool shown);
		void Update(const World& world, const Population& creatures, const glm::vec3& player, float night);
		const std::vector<Mark>& All() const { return m_Marks; }
		void Build(std::uint16_t tile, std::vector<BodyPart>& out) const;

	private:
		bool m_Shown = false;
		int m_Strip = 0;                  // the next one to look at
		glm::ivec3 m_Center{ 0 };         // of the round under way
		std::vector<Mark> m_Marks, m_Next;
	};
}
