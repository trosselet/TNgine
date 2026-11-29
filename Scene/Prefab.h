#ifndef PREFAB_H__INCLUDED
#define PREFAB_H__INCLUDED

#include <string>
#include <string_view>
#include <unordered_map>

#include <glm/glm.hpp>

#include "SceneSerializer.h"

namespace TNgine
{
	// Prefabs: an entity and its children saved as a reusable file (.tprefab), placed in scenes
	// as many times as needed (each copy gets new UUIDs):
	//
	//   { "format": "TNgine.Prefab", "version": 1, "name": "Crate", "entities": [ ...like a scene... ] }
	//
	// The root's position is not saved (a prefab is placed where it is instantiated); its rotation
	// and scale are. Asset references (meshes, textures, models) are saved by name, like scenes.
	class Prefab
	{
	public:
		static constexpr int kFormatVersion = 1;

		static SceneSerializer::Json Save(Scene& scene, Entity root, const SceneSerializerContext& context);
		// Creates the entities under `parent` (none: at the scene root), root at `position`
		// (local to the parent). Returns the root, or an invalid entity when the data is not a prefab.
		// PrefabLibrary::Instantiate also marks the root with a PrefabInstanceComponent.
		static Entity Instantiate(Scene& scene, const SceneSerializer::Json& prefab, const SceneSerializerContext& context,
			const glm::vec3& position = glm::vec3(0.0f), Entity parent = {}, std::string* error = nullptr);

		static bool SaveToFile(Scene& scene, Entity root, const std::string& path, const SceneSerializerContext& context, std::string* error = nullptr);
		// path: "Prefabs://Crate.tprefab" (VFS) or a disk path.
		static bool LoadFile(const std::string& path, SceneSerializer::Json& out, std::string* error = nullptr);
	};

	// Loaded prefabs by path, so instantiating one again (a spawner) does not read the file again.
	class PrefabLibrary
	{
	public:
		explicit PrefabLibrary(SceneSerializerContext context = {}) : m_Context(context) {}

		void SetContext(const SceneSerializerContext& context) { m_Context = context; }

		// Invalid entity (logged once per path) when the file is missing or broken.
		Entity Instantiate(Scene& scene, const std::string& path, const glm::vec3& position = glm::vec3(0.0f), Entity parent = {});
		bool Save(Scene& scene, Entity root, const std::string& path, std::string* error = nullptr);

		void Forget(const std::string& path) { m_Prefabs.erase(path); m_Failed.erase(path); }

		// The roots of the prefab's copies in a scene (PrefabInstanceComponent::Path == path).
		static std::vector<Entity> FindInstances(Scene& scene, const std::string& path);
		void Clear() { m_Prefabs.clear(); m_Failed.clear(); }

	private:
		SceneSerializerContext m_Context;
		std::unordered_map<std::string, SceneSerializer::Json> m_Prefabs;
		std::unordered_map<std::string, bool> m_Failed;
	};
}

#endif // !PREFAB_H__INCLUDED
