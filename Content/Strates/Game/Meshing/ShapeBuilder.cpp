#include "ShapeBuilder.h"

namespace Strates
{
	VoxelVertex MakeVertex(int x, int y, int z, int shade, std::uint16_t tile, int u, int v, int face, std::uint32_t flags, int sky, int glow, std::uint16_t color)
	{
		VoxelVertex vertex;
		vertex.Place = std::uint32_t(x) | (std::uint32_t(y) << 10) | (std::uint32_t(z) << 20) | (std::uint32_t(shade) << 30);
		vertex.Surface = tile | (std::uint32_t(u) << 10) | (std::uint32_t(v) << 15) | (std::uint32_t(face) << 20) | (flags << 23);
		vertex.Light = std::uint32_t(sky) | (std::uint32_t(glow) << 8) | (std::uint32_t(color) << 16);
		return vertex;
	}

	const std::array<glm::ivec3, 4>& FaceCorners(int face)
	{
		static const std::array<glm::ivec3, 4> corners[kFaces] = {
			{ { { 1, 0, 1 }, { 1, 0, 0 }, { 1, 1, 0 }, { 1, 1, 1 } } },   // +X
			{ { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 1 }, { 0, 1, 0 } } },   // -X
			{ { { 0, 1, 1 }, { 1, 1, 1 }, { 1, 1, 0 }, { 0, 1, 0 } } },   // +Y
			{ { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 0, 1 }, { 0, 0, 1 } } },   // -Y
			{ { { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } } },   // +Z
			{ { { 1, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } } },   // -Z
		};
		return corners[face];
	}

	void ShapeBuilder::Quad(const std::array<glm::vec3, 4>& corners, const std::array<glm::vec2, 4>& uv, Face face, std::uint16_t tile, std::uint32_t flags, std::uint32_t flagsFrom)
	{
		auto& out = m_Mesh.Of(m_Pass);
		for (std::uint32_t i = 0; i < 4; ++i)
		{
			const glm::ivec3 p = m_Cell.Local * 16 + glm::ivec3(glm::round(corners[i] * 16.0f));
			const glm::ivec2 t = glm::ivec2(glm::round(uv[i] * 16.0f));
			out.push_back(MakeVertex(p.x, p.y, p.z, 3, tile, t.x, t.y, int(face), i >= flagsFrom ? flags : 0u, (m_Cell.Light >> 4) * 17, (m_Cell.Light & 15) * 17, m_Cell.Color));
		}
	}

	void ShapeBuilder::Cross(std::uint16_t tile, float height) { Blades(tile, height, m_Cell.Seed, 2); }

	// What moves is a matter of place alone: the foot of a cell goes with the top of the one under it.
	void ShapeBuilder::Stem(std::uint16_t stem, std::uint16_t tip) { Blades(m_Cell.Over ? stem : tip, 1.0f, m_Cell.Root, m_Cell.Under ? 0 : 2); }

	void ShapeBuilder::Blades(std::uint16_t tile, float height, std::uint32_t seed, std::uint32_t swaysFrom)
	{
		// Moved a little from the middle, so that a meadow does not show its grid.
		const glm::vec3 shift(float(seed & 3) / 16.0f - 0.09f, 0.0f, float((seed >> 2) & 3) / 16.0f - 0.09f);
		const glm::vec3 a(0.15f, 0, 0.15f), b(0.85f, 0, 0.85f), c(0.15f, 0, 0.85f), d(0.85f, 0, 0.15f), up(0, height, 0);
		if (m_Boxes) m_Boxes->Add(a + shift, b + shift + up);
		const std::array<glm::vec2, 4> uv = { { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } } };
		auto blade = [&](glm::vec3 from, glm::vec3 to)
		{
			from += shift; to += shift;
			Quad({ from, to, to + up, from + up }, uv, Face::Up, tile, VoxelSways, swaysFrom);
			Quad({ to, from, from + up, to + up }, uv, Face::Up, tile, VoxelSways, swaysFrom);
		};
		blade(a, b);
		blade(c, d);
	}

	void ShapeBuilder::Box(const glm::vec3& low, const glm::vec3& high, const std::array<std::uint16_t, kFaces>& tiles, std::uint32_t flags, bool onlyOpen)
	{
		if (m_Boxes) m_Boxes->Add(low, high);
		if (m_Seen) m_Seen->push_back({ { low, high }, tiles });
		for (int face = 0; face < kFaces; ++face)
		{
			if (onlyOpen && !m_Cell.Open[std::size_t(face)] && (face != int(Face::Up) || high.y >= 1.0f)) continue;
			std::array<glm::vec3, 4> corners;
			std::array<glm::vec2, 4> uv;
			for (std::size_t i = 0; i < 4; ++i)
			{
				const glm::vec3 p = glm::mix(low, high, glm::vec3(FaceCorners(face)[i]));
				corners[i] = p;
				uv[i] = face / 2 == 1 ? glm::vec2(p.x, p.z) : glm::vec2(face / 2 == 0 ? p.z : p.x, 1.0f - p.y);
			}
			Quad(corners, uv, Face(face), tiles[std::size_t(face)], flags);
		}
	}

	void ShapeBuilder::Fluid(std::uint16_t tile)
	{
		const bool full = m_Cell.Rise == std::array<float, 4>{ 1.0f, 1.0f, 1.0f, 1.0f };
		for (int face = 0; face < kFaces; ++face)
		{
			if (!m_Cell.Open[std::size_t(face)]) continue;
			std::array<glm::vec3, 4> corners;
			std::array<glm::vec2, 4> uv;
			for (std::size_t i = 0; i < 4; ++i)
			{
				glm::vec3 p(FaceCorners(face)[i]);
				p.y *= m_Cell.Rise[std::size_t(p.x + 2.0f * p.z)];
				corners[i] = p;
				uv[i] = face / 2 == 1 ? glm::vec2(p.x, p.z) : glm::vec2(face / 2 == 0 ? p.z : p.x, 1.0f - p.y);
			}
			Quad(corners, uv, Face(face), tile, face == int(Face::Up) && !full ? VoxelWaves : 0u);
		}
	}
}
