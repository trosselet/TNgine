#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace Strates
{
	// The places one marks on the map, to find them again.
	class Pins
	{
	public:
		static constexpr std::size_t kMost = 8;
		static constexpr std::uint32_t kColors[kMost] = { 0xFF6F91, 0x6FD3FF, 0xB6F06A, 0xFFB545, 0xC79BFF, 0xFFF07A, 0x7CF0C8, 0xFF8A5C };

		struct Pin { glm::ivec2 At{ 0 }; int Color = 0; };

		// Takes away the nearest one within `reach` blocks, else puts one there. False: there are too many.
		bool Toggle(const glm::ivec2& at, float reach);
		const std::vector<Pin>& All() const { return m_All; }

		std::string Save() const;
		void Load(const std::string& text);

	private:
		std::vector<Pin> m_All;
	};
}
