#pragma once

#include <vector>

#include "SectionMesh.h"
#include "BodyPart.h"
#include "Edge.h"
#include "MapPicture.h"
#include "TileSet.h"

namespace Strates
{
	// What the world looks like this frame (colours are linear light).
	struct FrameView
	{
		glm::vec3 Eye{ 0.0f };
		glm::mat4 Rotation{ 1.0f };        // world to view, without the translation
		float FovY = 1.2f;
		float ViewDistance = 160.0f;       // where the fog closes
		float Time = 0.0f;                 // seconds, for the wind and the water

		glm::vec3 SunDirection{ 0, 1, 0 }; // towards the sun
		glm::vec3 SunLight{ 1.0f };
		glm::vec3 SkyLight{ 0.5f };
		glm::vec3 Zenith{ 0.2f, 0.4f, 0.8f };
		glm::vec3 Horizon{ 0.7f, 0.8f, 0.9f };
		float Night = 0.0f;                // 0 day .. 1 night: stars and the ring
		float Embers = 0.0f;               // the light there is where no lamp and no sky shines
		bool Underwater = false;
		bool Molten = false;               // and it is not water
		float WaterSight = 26.0f;          // where the fog closes there

		bool HasTarget = false;            // the block aimed at, outlined
		glm::vec3 Target{ 0.0f };                 // its cell
		const std::vector<Edge>* Outline = nullptr;   // the edges of its shape, within the cell
		float Breaking = 0.0f;             // 0..1: how far it is from giving way

		std::vector<BodyPart> Bodies;      // the creatures
	};

	struct VoxelStats
	{
		int Sections = 0, Drawn = 0;
		std::size_t Triangles = 0;         // drawn
		std::size_t Bytes = 0;             // of vertices in memory
	};

	// Draws the world. The game only knows this: the executable gives the one that uses the engine's
	// graphics (App/VoxelRenderer), tests give one that does nothing.
	class IVoxelRenderer
	{
	public:
		virtual ~IVoxelRenderer() = default;
		virtual void SetTiles(const TileSet& tiles) = 0;
		// Replaces the mesh of a section (its place in the world, in sections). An empty one removes it.
		virtual void SetSection(const glm::ivec3& section, const SectionMesh& mesh) = 0;
		virtual void Clear() = 0;
		virtual void SetView(const FrameView& view) = 0;
		// The small map, over that view: to give again for each frame that shows it.
		virtual void SetMap(const MapPicture& map) = 0;
		// A picture for the interface (UI::Context::Image); kept until Clear.
		virtual std::uint32_t AddPicture(const std::vector<Pixel>& pixels, int size) = 0;
		virtual VoxelStats Stats() const = 0;
	};
}
