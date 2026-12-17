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
		std::vector<float> MorphWeights;         // of its morph targets at rest
	};

	struct ModelNode
	{
		std::string Name;
		int Parent = -1;                         // always before the node in ModelData::Nodes
		glm::vec3 Position = glm::vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 Scale = glm::vec3(1.0f);
		int Mesh = -1;                           // index in ModelData::Meshes, -1 = none
		int Skin = -1;                           // index in ModelData::Skins (the mesh is skinned), -1 = none
		std::vector<float> MorphWeights;         // the mesh's targets at rest here (empty: the mesh's own, or none)
	};

	// A skeleton: the nodes that deform a skinned mesh, and how each sat in the bind pose.
	struct ModelSkin
	{
		std::string Name;
		std::vector<int> Joints;                 // node indices (ModelData::Nodes)
		std::vector<glm::mat4> InverseBind;      // one per joint: mesh space -> the joint's space in the bind pose
	};

	// One animated property of one node: keyframe times and values (vec3 in xyz, or a quaternion x, y, z, w).
	struct ModelAnimationChannel
	{
		enum class Property : uint8_t { Translation, Rotation, Scale, Weights };
		enum class Interpolation : uint8_t { Linear, Step, Cubic };   // Cubic: curves with a tangent on each side of a key
		int Node = -1;                           // index in ModelData::Nodes
		Property Target = Property::Translation;
		Interpolation Mode = Interpolation::Linear;
		std::vector<float> Times;                // seconds, increasing
		std::vector<glm::vec4> Values;           // one per time
		std::vector<float> Weights;              // morph target weights: as many per time as the mesh has targets
		// Cubic: how fast the value changes (per second) coming to each key and leaving it.
		std::vector<glm::vec4> TangentsIn, TangentsOut;
		std::vector<float> WeightTangentsIn, WeightTangentsOut;
	};

	// A clip (walk, run, open...): channels over its duration.
	struct ModelAnimation
	{
		std::string Name;
		float Duration = 0.0f;                   // the last keyframe's time
		std::vector<ModelAnimationChannel> Channels;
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
		std::vector<ModelSkin> Skins;
		std::vector<ModelAnimation> Animations;
	};
}

#endif // !MODEL_DATA_H__INCLUDED
