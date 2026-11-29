#include "ModelInstance.h"

#include <glm/gtc/quaternion.hpp>

#include "Components.h"

using namespace TNgine;

namespace
{
	std::string FileStem(const std::string& path)
	{
		const size_t slash = path.find_last_of("/\\");
		std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
		const size_t dot = name.rfind('.');
		return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
	}

	void SetPart(Entity entity, const Model::Part& part)
	{
		auto& renderer = entity.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = part.MeshAsset;
		renderer.Color = part.Color;
		renderer.Texture = part.Texture;
	}
}

Entity TNgine::InstantiateModel(Scene& scene, const Model& model, Entity parent)
{
	Entity root = scene.CreateEntity(FileStem(model.Path), parent);

	std::vector<Entity> entities;
	entities.reserve(model.Nodes.size());
	for (const ModelNode& node : model.Nodes)
	{
		// Parents come first, so the parent entity already exists.
		const Entity nodeParent = node.Parent >= 0 ? entities[size_t(node.Parent)] : root;
		Entity entity = scene.CreateEntity(node.Name, nodeParent);

		TransformComponent& transform = entity.GetTransform();
		transform.Position = node.Position;
		transform.Rotation = glm::eulerAngles(node.Rotation);
		transform.Scale = node.Scale;

		if (node.Mesh >= 0 && size_t(node.Mesh) < model.Meshes.size())
		{
			const auto& parts = model.Meshes[size_t(node.Mesh)];
			if (parts.size() == 1)
			{
				SetPart(entity, parts[0]);
			}
			else
			{
				for (size_t i = 0; i < parts.size(); ++i)
				{
					SetPart(scene.CreateEntity(node.Name + " [" + std::to_string(i) + "]", entity), parts[i]);
				}
			}
		}
		entities.push_back(entity);
	}
	return root;
}
