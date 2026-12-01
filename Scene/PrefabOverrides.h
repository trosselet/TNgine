#ifndef PREFAB_OVERRIDES_H__INCLUDED
#define PREFAB_OVERRIDES_H__INCLUDED

#include <string>
#include <vector>

#include "SceneSerializer.h"

namespace TNgine
{
	// What a prefab's copy changed compared to its prefab (Unity's overrides): a field of a
	// component on one of its entities, or a whole component it added. When the prefab changes
	// (Apply from another copy), every copy is rebuilt from it and keeps its own overrides.
	struct PrefabOverride
	{
		std::string Path;        // the entity, by names from the root: "" (root), "Lamp", "Lamp/Bulb"
		std::string Component;   // "MeshRenderer"
		std::string Field;       // "color"; empty: the whole component (added on the copy)
		SceneSerializer::Json Value;

		std::string Describe() const;   // "Lamp/Bulb: PointLight.range"
	};

	namespace PrefabOverrides
	{
		// The copy rooted at `root` against the prefab's data ({ "entities": [...] } of Prefab::Save).
		// The root's position (where the copy stands) is never an override.
		std::vector<PrefabOverride> Diff(const SceneSerializer::Json& prefab, Scene& scene, Entity root, const SceneSerializerContext& context);
		// Writes overrides onto a copy (a fresh one from the new prefab); returns how many landed.
		int Apply(Scene& scene, Entity root, const std::vector<PrefabOverride>& overrides, const SceneSerializerContext& context);
	}
}

#endif // !PREFAB_OVERRIDES_H__INCLUDED
