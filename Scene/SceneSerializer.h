#ifndef SCENE_SERIALIZER_H__INCLUDED
#define SCENE_SERIALIZER_H__INCLUDED

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <Render/Mesh/MeshLibrary.h>
#include <Render/Model/ModelData.h>
#include <Render/Texture/TextureLibrary.h>

#include "Scene.h"

namespace TNgine
{
	// What the serializer needs to resolve asset references.
	struct SceneSerializerContext
	{
		const MeshLibrary* Meshes = nullptr;
		const TextureLibrary* Textures = nullptr;   // optional: MeshRenderer textures
		// Optional: an Animator's clips (the model it was imported from), loaded on demand.
		std::function<std::shared_ptr<const std::vector<ModelAnimation>>(const std::string&)> LoadClips;
	};

	// Saves / loads scenes as JSON (.tscene):
	//
	//   { "format": "TNgine.Scene", "version": 1, "name": "Sandbox",
	//     "entities": [ { "id": "...", "name": "Player", "parent": "...",
	//                     "components": { "Transform": {...}, "MeshRenderer": {...} } } ] }
	//
	// Every component type is serialized by a registered handler. Built-in components are
	// registered by the engine; a game registers its own with RegisterComponent<T>().
	class SceneSerializer
	{
	public:
		using Json = nlohmann::ordered_json;   // keeps keys in writing order (readable files)

		static constexpr int kFormatVersion = 1;

		static bool SaveToFile(Scene& scene, const std::filesystem::path& path, const SceneSerializerContext& context, std::string* error = nullptr);
		static bool LoadFromFile(Scene& scene, const std::filesystem::path& path, const SceneSerializerContext& context, std::string* error = nullptr);

		static Json Save(Scene& scene, const SceneSerializerContext& context);
		// Replaces the content of `scene`.
		static bool Load(Scene& scene, const Json& data, const SceneSerializerContext& context, std::string* error = nullptr);

		// Custom component:
		//   SceneSerializer::RegisterComponent<Health>("Health",
		//       [](const Health& h, Json& j) { j["value"] = h.Value; },
		//       [](Health& h, const Json& j, const SceneSerializerContext&) { h.Value = j.value("value", 100.0f); });
		template<typename T>
		static void RegisterComponent(const std::string& name,
			std::function<void(const T&, Json&)> save,
			std::function<void(T&, const Json&, const SceneSerializerContext&)> load)
		{
			ComponentHandler handler;
			handler.Name = name;
			handler.Has = [](Entity e) { return e.HasComponent<T>(); };
			handler.Save = [save](Entity e, Json& j) { save(e.GetComponent<T>(), j); };
			handler.Load = [load](Entity e, const Json& j, const SceneSerializerContext& c)
			{
				T& component = e.HasComponent<T>() ? e.GetComponent<T>() : e.AddComponent<T>();
				load(component, j, c);
			};
			Register(std::move(handler));
		}

		static std::vector<std::string> GetRegisteredComponents();

		// One component as JSON, by its registered name ("Transform", "MeshRenderer"...): copy /
		// paste of component values in editors. False when the entity does not have it.
		static bool SaveComponent(Entity entity, const std::string& name, const SceneSerializerContext& context, Json& out);
		// Writes one component (added when missing) from JSON saved by SaveComponent.
		static bool LoadComponent(Entity entity, const std::string& name, const Json& data, const SceneSerializerContext& context);

		// Deep copy of an entity and its children (new UUIDs), placed under the same parent.
		// Copies every registered component; returns the copy of `entity`.
		static Entity Duplicate(Scene& scene, Entity entity, const SceneSerializerContext& context);

	private:
		friend class Prefab;   // writes / creates entity trees

		struct ComponentHandler
		{
			std::string Name;
			std::function<bool(Entity)> Has;
			std::function<void(Entity, Json&)> Save;
			std::function<void(Entity, const Json&, const SceneSerializerContext&)> Load;
		};

		static void WriteEntityTree(Scene& scene, Entity entity, const SceneSerializerContext& context, Json& out);
		static void WriteComponent(const ComponentHandler& handler, Entity entity, const SceneSerializerContext& context, Json& data);
		// keepIds: restore UUIDs from the data (load) or keep the fresh ones (duplicate).
		static std::vector<Entity> CreateEntities(Scene& scene, const Json& entities, const SceneSerializerContext& context, bool keepIds);

		static void Register(ComponentHandler handler);
		static std::vector<ComponentHandler>& Handlers();
	};
}

#endif // !SCENE_SERIALIZER_H__INCLUDED
