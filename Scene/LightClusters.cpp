#include "LightClusters.h"

#include <algorithm>
#include <cmath>

using namespace TNgine;

uint32 LightClusters::SliceOf(float depth) const
{
	if (!(depth > Near)) return 0;
	return std::min(1u + static_cast<uint32>(std::log2(depth / Near) * m_SliceScale), Slices - 1);
}

uint32 LightClusters::CellAt(float u, float v, float depth) const
{
	const uint32 x = std::min(static_cast<uint32>(std::max(u, 0.0f) * Columns), Columns - 1);
	const uint32 y = std::min(static_cast<uint32>(std::max(v, 0.0f) * Rows), Rows - 1);
	return (SliceOf(depth) * Rows + y) * Columns + x;
}

void LightClusters::Build(const glm::mat4& view, const glm::mat4& projection, const std::vector<Light>& lights)
{
	m_Pairs.clear();
	m_Most = 0;

	// View space with the depth counted forwards.
	struct Local { glm::vec3 Center; glm::vec3 Direction; };
	std::vector<Local> locals;
	locals.reserve(lights.size());
	float furthest = Near * 2.0f;
	for (const Light& light : lights)
	{
		const glm::vec3 c(view * glm::vec4(light.Position, 1.0f));
		const glm::vec3 d = glm::mat3(view) * light.Direction;
		locals.push_back({ { c.x, c.y, -c.z }, { d.x, d.y, -d.z } });
		furthest = std::max(furthest, -c.z + light.Range);
	}
	m_SliceScale = static_cast<float>(Slices - 1) / std::log2(furthest / Near);

	const bool orthographic = projection[3][3] == 1.0f;
	float depths[Slices + 1];
	depths[0] = orthographic ? -1e6f : 0.0f;
	for (uint32 s = 1; s <= Slices; ++s) depths[s] = Near * std::exp2(static_cast<float>(s - 1) / m_SliceScale);
	depths[Slices] = std::max(depths[Slices], furthest);

	// Where a place of the screen (-1..1) is at a depth, along one axis.
	const glm::vec2 scale(projection[0][0], projection[1][1]);
	const glm::vec2 shift = orthographic ? -glm::vec2(projection[3][0], projection[3][1]) : glm::vec2(projection[2][0], projection[2][1]);
	auto at = [&](int axis, float ndc, float depth) { return (ndc + shift[axis]) / scale[axis] * (orthographic ? 1.0f : depth); };
	auto squared = [](float p, float lo, float hi) { const float d = std::max({ lo - p, p - hi, 0.0f }); return d * d; };

	// What each column and each row of a slice covers.
	glm::vec2 columns[Slices][Columns], rows[Slices][Rows];
	for (uint32 s = 0; s < Slices; ++s)
	{
		const float z0 = depths[s], z1 = depths[s + 1];
		for (uint32 x = 0; x < Columns; ++x)
		{
			const float a = static_cast<float>(x) / Columns * 2.0f - 1.0f, b = static_cast<float>(x + 1) / Columns * 2.0f - 1.0f;
			columns[s][x] = { std::min(at(0, a, z0), at(0, a, z1)), std::max(at(0, b, z0), at(0, b, z1)) };
		}
		for (uint32 y = 0; y < Rows; ++y)
		{
			const float top = 1.0f - static_cast<float>(y) / Rows * 2.0f, bottom = 1.0f - static_cast<float>(y + 1) / Rows * 2.0f;
			rows[s][y] = { std::min(at(1, bottom, z0), at(1, bottom, z1)), std::max(at(1, top, z0), at(1, top, z1)) };
		}
	}

	for (uint32 i = 0; i < lights.size(); ++i)
	{
		const glm::vec3& c = locals[i].Center;
		const float r = lights[i].Range, r2 = r * r;
		if (!orthographic && c.z + r <= 0.0f) continue;   // behind the eye
		const uint32 firstSlice = SliceOf(c.z - r), lastSlice = SliceOf(c.z + r);
		const bool spot = lights[i].CosOuter >= -1.0f;
		const float cosine = lights[i].CosOuter, sine = std::sqrt(std::max(1.0f - cosine * cosine, 0.0f));
		for (uint32 s = firstSlice; s <= lastSlice; ++s)
		{
			const float z0 = depths[s], z1 = depths[s + 1];
			const float dz = squared(c.z, z0, z1);
			if (dz > r2) continue;
			// The sphere against each column and each row of this slice, then both together.
			float dx[Columns];
			uint32 x0 = Columns, x1 = 0;
			for (uint32 x = 0; x < Columns; ++x)
			{
				dx[x] = squared(c.x, columns[s][x].x, columns[s][x].y);
				if (dx[x] + dz <= r2) { x0 = std::min(x0, x); x1 = x + 1; }
			}
			if (x0 >= x1) continue;
			for (uint32 y = 0; y < Rows; ++y)
			{
				const float dy = squared(c.y, rows[s][y].x, rows[s][y].y);
				if (dy + dz > r2) continue;
				for (uint32 x = x0; x < x1; ++x)
				{
					if (dx[x] + dy + dz > r2) continue;
					if (spot)
					{
						// The cone against the cell's bounding sphere.
						const glm::vec3 lo(columns[s][x].x, rows[s][y].x, std::max(z0, c.z - r)), hi(columns[s][x].y, rows[s][y].y, std::min(z1, c.z + r));
						const glm::vec3 v = (lo + hi) * 0.5f - c;
						const float reach = glm::length(hi - lo) * 0.5f, along = glm::dot(v, locals[i].Direction);
						const float across = std::sqrt(std::max(glm::dot(v, v) - along * along, 0.0f));
						if (cosine * across - along * sine > reach || along < -reach) continue;
					}
					m_Pairs.emplace_back((s * Rows + y) * Columns + x, i);
				}
			}
		}
	}

	// Sorted by cell (counted first, then placed). Lights stay in order in each cell.
	constexpr uint32 kMostEntries = (1u << 20) - Cells - 1;   // what 20 bits can point to
	if (m_Pairs.size() > kMostEntries) m_Pairs.resize(kMostEntries);
	m_Data.assign(Cells + m_Pairs.size(), 0u);
	for (const auto& [cell, light] : m_Pairs) ++m_Data[cell];
	uint32 start = Cells;
	for (uint32 cell = 0; cell < Cells; ++cell)
	{
		const uint32 count = m_Data[cell];
		m_Most = std::max(m_Most, count);
		m_Data[cell] = start << 12;
		start += count;
	}
	for (const auto& [cell, light] : m_Pairs)
	{
		uint32& entry = m_Data[cell];
		const uint32 count = entry & MaxPerCell;
		if (count == MaxPerCell) continue;
		m_Data[(entry >> 12) + count] = light;
		++entry;
	}
}
