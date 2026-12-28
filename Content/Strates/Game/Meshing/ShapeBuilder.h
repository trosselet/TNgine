#pragma once

#include <Game/Render/SectionMesh.h>

namespace Strates
{
	// What a block with its own shape draws with (Block::BuildShape): faces placed in its cell, lit and
	// tinted by the mesher. Coordinates go from 0 to 1 across the cell.
	class ShapeBuilder
	{
	public:
		// The surroundings of the cell being drawn.
		struct Cell
		{
			glm::ivec3 Local{ 0 };          // in the section
			std::uint32_t Seed = 0;         // different from cell to cell
			std::uint8_t Light = 0;         // sky << 4 | block
			std::uint16_t Color = kWhite;
			std::uint32_t Root = 0;         // the same all the way up
			bool Under = false, Over = false;        // the same block is under it, over it
			std::array<bool, kFaces> Open{};         // faces to draw against each neighbour
			std::array<float, 4> Rise{ 1.0f, 1.0f, 1.0f, 1.0f };   // fluids: height at the corners, x + 2 z
		};

		ShapeBuilder(SectionMesh& mesh) : m_Mesh(mesh) {}
		void Begin(const Cell& cell, RenderPass pass) { m_Cell = cell; m_Pass = pass; }
		// Also notes what space the shape takes, box by box.
		struct Seen { CellBox Box; std::array<std::uint16_t, kFaces> Tiles; };
		void Record(BoxList* boxes, std::vector<Seen>* seen = nullptr) { m_Boxes = boxes; m_Seen = seen; }   // `seen`: only what is made of boxes

		void Cross(std::uint16_t tile, float height);
		// Crossed blades that go on from cell to cell as one: `stem` all along, `tip` at the top.
		void Stem(std::uint16_t stem, std::uint16_t tip);
		void Box(const glm::vec3& low, const glm::vec3& high, const std::array<std::uint16_t, kFaces>& tiles, std::uint32_t flags = VoxelGlows, bool onlyOpen = false);   // onlyOpen: not the faces a neighbour covers
		void Fluid(std::uint16_t tile);
		// Four corners, counter-clockwise seen from the front; UV in cells, V down.
		void Quad(const std::array<glm::vec3, 4>& corners, const std::array<glm::vec2, 4>& uv, Face face, std::uint16_t tile, std::uint32_t flags, std::uint32_t flagsFrom = 0);

	private:
		void Blades(std::uint16_t tile, float height, std::uint32_t seed, std::uint32_t swaysFrom);

		SectionMesh& m_Mesh;
		Cell m_Cell;
		BoxList* m_Boxes = nullptr;
		std::vector<Seen>* m_Seen = nullptr;
		RenderPass m_Pass = RenderPass::Opaque;
	};

	VoxelVertex MakeVertex(int x16, int y16, int z16, int shade, std::uint16_t tile, int u16, int v16, int face, std::uint32_t flags, int sky, int glow, std::uint16_t color);
	// The corners of a face of the unit cube, counter-clockwise seen from outside, from its lower left.
	const std::array<glm::ivec3, 4>& FaceCorners(int face);
}
