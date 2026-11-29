#ifndef MODEL_H__INCLUDED
#define MODEL_H__INCLUDED

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include <Render/Mesh/Mesh.h>

#include "ModelData.h"

namespace TNgine
{
	// A loaded model, ready to be placed in scenes (AssetManager::LoadModel, InstantiateModel).
	// Its meshes and textures are registered in the asset libraries under stable names, so
	// scenes that use them save and load like any other asset.
	struct Model
	{
		// One draw: a registered mesh and its material.
		struct Part
		{
			Ref<Mesh> MeshAsset;
			glm::vec4 Color = glm::vec4(1.0f);   // sRGB, like MeshRendererComponent::Color
			Ref<RHITexture> Texture;             // null = none (or CPU-only asset manager)
		};

		std::string Path;
		std::vector<ModelNode> Nodes;            // parents first; ModelNode::Mesh indexes Meshes
		std::vector<std::vector<Part>> Meshes;   // per mesh, per primitive
	};
}

#endif // !MODEL_H__INCLUDED
