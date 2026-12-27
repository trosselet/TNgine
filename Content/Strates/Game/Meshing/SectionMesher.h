#pragma once

#include <Game/Render/SectionMesh.h>
#include <Game/World/LightBuilder.h>

namespace Strates
{
	// The visible faces of section `section` of the middle column, with smooth light and shaded
	// corners. Runs on any thread.
	SectionMesh BuildSectionMesh(const ColumnNeighbourhood& around, int section, const BlockRegistry& blocks);
}
