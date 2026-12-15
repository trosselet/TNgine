#ifndef SCENE_LIGHT_CLUSTERS_H__INCLUDED
#define SCENE_LIGHT_CLUSTERS_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include <RHI/RHI.h>

namespace TNgine
{
	// Which point and spot lights may reach which part of the picture: the view is cut into a grid
	// (columns, rows, and slices of depth that grow with distance), each cell lists its lights, and a
	// pixel only shades those of its cell. Made on the CPU every frame. Must match lighting.glsl.
	class LightClusters
	{
	public:
		static constexpr uint32 Columns = 24, Rows = 14, Slices = 24;
		static constexpr uint32 Cells = Columns * Rows * Slices;
		static constexpr float Near = 0.5f;          // metres: the first slice goes from the eye to here
		static constexpr uint32 MaxPerCell = 4095;   // 12 bits (the other 20: where its list starts)

		struct Light
		{
			glm::vec3 Position = glm::vec3(0.0f);   // world
			float Range = 1.0f;
			glm::vec3 Direction = glm::vec3(0.0f);  // spots: unit
			float CosOuter = -2.0f;                 // spots: cosine of the half angle; below -1: a point light
		};

		void Build(const glm::mat4& view, const glm::mat4& projection, const std::vector<Light>& lights);

		// For each cell (start of its list << 12) | count, then the lists (indices of lights).
		const std::vector<uint32>& GetData() const { return m_Data; }
		// xy: columns and rows per pixel of the target, z: slices per doubling of the depth, w: Near.
		glm::vec4 GetParams(float width, float height) const { return { Columns / width, Rows / height, m_SliceScale, Near }; }

		// The cell of a place on the screen (0..1, from the top left) at a depth along the view (metres).
		uint32 CellAt(float u, float v, float depth) const;
		uint32 GetMostInCell() const { return m_Most; }

	private:
		uint32 SliceOf(float depth) const;

		std::vector<uint32> m_Data;
		std::vector<std::pair<uint32, uint32>> m_Pairs;   // cell, light
		float m_SliceScale = 1.0f;
		uint32 m_Most = 0;
	};
}

#endif // !SCENE_LIGHT_CLUSTERS_H__INCLUDED
