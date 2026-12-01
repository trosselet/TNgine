#include "PrefabOverrides.h"

#include <unordered_map>

#include "Prefab.h"

namespace TNgine
{
	namespace
	{
		using Json = SceneSerializer::Json;

		// Entity data by path of names (a second sibling with the same name: "Leg#2").
		std::unordered_map<std::string, const Json*> ByPath(const Json& entities)
		{
			std::unordered_map<std::string, const Json*> byId;
			std::unordered_map<std::string, std::string> pathOfId;
			std::unordered_map<std::string, const Json*> byPath;
			std::unordered_map<std::string, int> seen;   // parent path + name -> count
			for (const Json& e : entities)
			{
				const std::string id = e.value("id", std::string());
				const std::string parent = e.contains("parent") ? e["parent"].get<std::string>() : std::string();
				const std::string name = e.value("name", std::string("Entity"));
				std::string path;
				if (parent.empty() || !pathOfId.count(parent))
				{
					path = "";   // the root (written first)
					if (byPath.count(path)) continue;
				}
				else
				{
					const std::string& parentPath = pathOfId[parent];
					const std::string key = parentPath + "/" + name;
					const int n = ++seen[key];
					path = (parentPath.empty() ? std::string() : parentPath + "/") + name + (n > 1 ? "#" + std::to_string(n) : std::string());
				}
				pathOfId[id] = path;
				byPath[path] = &e;
			}
			return byPath;
		}

		void CollectEntities(Scene& scene, Entity entity, const std::string& path, std::unordered_map<std::string, Entity>& out)
		{
			out[path] = entity;
			std::unordered_map<std::string, int> seen;
			for (entt::entity handle : entity.GetChildren())
			{
				Entity child = scene.Wrap(handle);
				const int n = ++seen[child.GetName()];
				const std::string childPath = (path.empty() ? std::string() : path + "/") + child.GetName() + (n > 1 ? "#" + std::to_string(n) : std::string());
				CollectEntities(scene, child, childPath, out);
			}
		}
	}

	std::string PrefabOverride::Describe() const
	{
		return (Path.empty() ? std::string("(root)") : Path) + ": " + Component + (Field.empty() ? std::string(" (added)") : "." + Field);
	}

	namespace PrefabOverrides
	{
		std::vector<PrefabOverride> Diff(const Json& prefab, Scene& scene, Entity root, const SceneSerializerContext& context)
		{
			std::vector<PrefabOverride> overrides;
			if (!root || !prefab.is_object()) return overrides;
			// The copy written like a prefab (no ids of the scene's parent, root at the origin).
			const Json copy = Prefab::Save(scene, root, context);
			const Json prefabList = prefab.value("entities", Json::array());   // kept alive: ByPath points into them
			const Json copyList = copy.value("entities", Json::array());
			const auto prefabEntities = ByPath(prefabList);
			const auto copyEntities = ByPath(copyList);

			for (const auto& [path, entity] : copyEntities)
			{
				auto original = prefabEntities.find(path);
				if (original == prefabEntities.end()) continue;   // an entity added on the copy: not tracked
				const Json components = entity->value("components", Json::object());
				const Json originalComponents = original->second->value("components", Json::object());
				for (auto c = components.begin(); c != components.end(); ++c)
				{
					if (c.key() == "PrefabInstance") continue;
					if (!originalComponents.contains(c.key()))
					{
						overrides.push_back({ path, c.key(), {}, c.value() });
						continue;
					}
					const Json& before = originalComponents[c.key()];
					if (!c.value().is_object()) continue;
					for (auto f = c.value().begin(); f != c.value().end(); ++f)
					{
						if (path.empty() && c.key() == "Transform") continue;   // where the copy stands, kept by itself
						if (!before.contains(f.key()) || before[f.key()] != f.value()) overrides.push_back({ path, c.key(), f.key(), f.value() });
					}
				}
			}
			return overrides;
		}

		int Apply(Scene& scene, Entity root, const std::vector<PrefabOverride>& overrides, const SceneSerializerContext& context)
		{
			if (!root) return 0;
			std::unordered_map<std::string, Entity> entities;
			CollectEntities(scene, root, "", entities);
			int applied = 0;
			for (const PrefabOverride& o : overrides)
			{
				auto it = entities.find(o.Path);
				if (it == entities.end()) continue;   // the prefab lost that entity
				Entity entity = it->second;
				if (o.Field.empty())
				{
					if (SceneSerializer::LoadComponent(entity, o.Component, o.Value, context)) ++applied;
					continue;
				}
				Json data;
				if (!SceneSerializer::SaveComponent(entity, o.Component, context, data)) continue;   // the prefab removed that component
				data[o.Field] = o.Value;
				if (SceneSerializer::LoadComponent(entity, o.Component, data, context)) ++applied;
			}
			return applied;
		}
	}
}
