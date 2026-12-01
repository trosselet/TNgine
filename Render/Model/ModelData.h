#ifndef MODEL_DATA_H__INCLUDED
#define MODEL_DATA_H__INCLUDED

#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Render/Mesh/Mesh.h>
#include <Render/Texture/Image.h>

namespace TNgine
{
	// An imported model on the CPU, independent of the file format (filled by GltfImporter).

	struct ModelMaterial
	{
		std::string Name;
		// Factors are linear like in glTF; images index ModelData::Images, -1 = none.
		glm::vec4 BaseColor = glm::vec4(1.0f);
		int BaseColorImage = -1;                 // sRGB
		float Metallic = 1.0f;                   // glTF defaults
		float Roughness = 1.0f;
		int MetallicRoughnessImage = -1;         // linear, G: roughness, B: metallic
		int NormalImage = -1;                    // linear
		float NormalScale = 1.0f;
		int OcclusionImage = -1;                 // linear, R
		float OcclusionStrength = 1.0f;
		glm::vec3 Emissive = glm::vec3(0.0f);    // emissiveFactor x KHR_materials_emissive_strength
		int EmissiveImage = -1;                  // sRGB
		std::string AlphaMode = "OPAQUE";        // OPAQUE, MASK, BLEND
		float AlphaCutoff = 0.5f;
		bool DoubleSided = false;
	};

	// One draw: geometry with a single material.
	struct ModelPrimitive
	{
		MeshData Geometry;
		int Material = -1;                       // index in ModelData::Materials, -1 = default
	};

	struct ModelMesh
	{
		std::string Name;
		std::vector<ModelPrimitive> Primitives;
	};

	struct ModelNode
	{
		std::string Name;
		int Parent = -1;                         // always before the node in ModelData::Nodes
		glm::vec3 Position = glm::vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 Scale = glm::vec3(1.0f);
		int Mesh = -1;                           // index in ModelData::Meshes, -1 = none
	};

	struct ModelImage
	{
		Image Pixels;
		// Where the image comes from: the file path when it is a separate file (shared with other
		// models and scenes), empty when it is embedded in the model file.
		std::string SourcePath;
	};

	struct ModelData
	{
		std::vector<ModelNode> Nodes;            // parents first
		std::vector<ModelMesh> Meshes;
		std::vector<ModelMaterial> Materials;
		std::vector<ModelImage> Images;
	};
}

#endif // !MODEL_DATA_H__INCLUDED
