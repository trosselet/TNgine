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

	void SetPart(Entity entity, const Model::Part& part, const std::vector<float>& morphWeights)
	{
		if (part.MeshAsset && !part.MeshAsset->GetMorphNames().empty())
		{
			auto& morph = entity.AddComponent<MorphTargetsComponent>();
			morph.Weights = morphWeights;
			morph.Weights.resize(part.MeshAsset->GetMorphNames().size(), 0.0f);
		}
		auto& renderer = entity.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = part.MeshAsset;
		static_cast<MaterialParams&>(renderer) = part.Material;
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
			static const std::vector<float> none;
			const std::vector<float>& weights = !node.MorphWeights.empty() ? node.MorphWeights : size_t(node.Mesh) < model.MorphWeights.size() ? model.MorphWeights[size_t(node.Mesh)] : none;
			if (parts.size() == 1)
			{
				SetPart(entity, parts[0], weights);
			}
			else
			{
				for (size_t i = 0; i < parts.size(); ++i)
				{
					SetPart(scene.CreateEntity(node.Name + " [" + std::to_string(i) + "]", entity), parts[i], weights);
				}
			}
		}
		entities.push_back(entity);
	}

	// Skinned meshes: their joints are the node entities just made.
	for (size_t n = 0; n < model.Nodes.size(); ++n)
	{
		const ModelNode& node = model.Nodes[n];
		if (node.Skin < 0 || size_t(node.Skin) >= model.Skins.size()) continue;
		const ModelSkin& skin = model.Skins[size_t(node.Skin)];
		SkinnedMeshComponent component;
		for (size_t j = 0; j < skin.Joints.size(); ++j)
		{
			const int joint = skin.Joints[j];
			component.Joints.push_back(joint >= 0 && size_t(joint) < entities.size() ? entities[size_t(joint)].GetUUID() : 0);
			component.InverseBind.push_back(skin.InverseBind[j]);
		}
		Entity entity = entities[n];
		if (entity.HasComponent<MeshRendererComponent>()) entity.AddComponent<SkinnedMeshComponent>(component);
		for (entt::entity child : entity.GetChildren())
		{
			Entity part = scene.Wrap(child);
			if (part.HasComponent<MeshRendererComponent>() && !part.HasComponent<SkinnedMeshComponent>()) part.AddComponent<SkinnedMeshComponent>(component);
		}
	}

	// Clips: an animator on the root drives the node entities.
	if (!model.Animations.empty() || !model.Skins.empty())
	{
		auto& animator = root.AddComponent<AnimatorComponent>();
		animator.ModelPath = model.Path;
		for (Entity entity : entities) animator.Nodes.push_back(entity.GetUUID());
		animator.Clips = std::make_shared<std::vector<ModelAnimation>>(model.Animations);
		if (!model.Animations.empty()) animator.Clip = model.Animations[0].Name;
	}
	return root;
}
