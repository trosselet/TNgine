#include <cstring>
#include <fstream>

#include <doctest/doctest.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <Render/Assets/AssetManager.h>
#include <Render/Model/GltfImporter.h>
#include <Scene/Components.h>
#include <Scene/ModelAnimator.h>
#include <Scene/ModelInstance.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Tests;

namespace
{
	// A skinned triangle on two bones, and a clip: Bone B turns 90 degrees around Z over 1 s, and
	// the root jumps (STEP) to x = 2 at 2 s.
	//   nodes: Root -> { Mesh (skin 0), Bone A -> Bone B (1 m up) }
	std::string WriteSkinnedModel(const std::filesystem::path& dir)
	{
		std::vector<uint8> buffer;
		nlohmann::json views = nlohmann::json::array(), accessors = nlohmann::json::array();
		auto add = [&](const void* data, size_t size, int componentType, size_t count, const char* type)
		{
			while (buffer.size() % 4) buffer.push_back(0);
			const size_t offset = buffer.size();
			buffer.insert(buffer.end(), static_cast<const uint8*>(data), static_cast<const uint8*>(data) + size);
			views.push_back({ { "buffer", 0 }, { "byteOffset", offset }, { "byteLength", size } });
			accessors.push_back({ { "bufferView", views.size() - 1 }, { "componentType", componentType }, { "count", count }, { "type", type } });
			return static_cast<int>(accessors.size() - 1);
		};
		const float positions[] = { 0, 0, 0,  1, 0, 0,  0, 2, 0 };
		const uint16 joints[] = { 0, 0, 0, 0,  0, 0, 0, 0,  1, 0, 0, 0 };
		const float weights[] = { 1, 0, 0, 0,  2, 0, 0, 0,  1, 0, 0, 0 };   // the second one unnormalized on purpose
		const uint32 indices[] = { 0, 1, 2 };
		const float inverseBind[] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,     1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1 };
		const float rotationTimes[] = { 0.0f, 1.0f };
		const float s = std::sin(glm::quarter_pi<float>());
		const float rotations[] = { 0, 0, 0, 1,  0, 0, s, s };
		const float stepTimes[] = { 0.0f, 2.0f };
		const float steps[] = { 0, 0, 0,  2, 0, 0 };
		const int position = add(positions, sizeof(positions), 5126, 3, "VEC3");
		const int joint = add(joints, sizeof(joints), 5123, 3, "VEC4");
		const int weight = add(weights, sizeof(weights), 5126, 3, "VEC4");
		const int index = add(indices, sizeof(indices), 5125, 3, "SCALAR");
		const int binds = add(inverseBind, sizeof(inverseBind), 5126, 2, "MAT4");
		const int rotationTime = add(rotationTimes, sizeof(rotationTimes), 5126, 2, "SCALAR");
		const int rotation = add(rotations, sizeof(rotations), 5126, 2, "VEC4");
		const int stepTime = add(stepTimes, sizeof(stepTimes), 5126, 2, "SCALAR");
		const int step = add(steps, sizeof(steps), 5126, 2, "VEC3");

		nlohmann::json gltf = {
			{ "asset", { { "version", "2.0" } } },
			{ "scene", 0 },
			{ "scenes", { { { "nodes", { 0 } } } } },
			{ "nodes", {
				{ { "name", "Root" }, { "children", { 1, 2 } } },
				{ { "name", "Mesh" }, { "mesh", 0 }, { "skin", 0 } },
				{ { "name", "Bone A" }, { "children", { 3 } } },
				{ { "name", "Bone B" }, { "translation", { 0, 1, 0 } } } } },
			{ "skins", { { { "joints", { 2, 3 } }, { "inverseBindMatrices", binds } } } },
			{ "meshes", { { { "primitives", { { { "attributes", { { "POSITION", position }, { "JOINTS_0", joint }, { "WEIGHTS_0", weight } } }, { "indices", index } } } } } } },
			{ "animations", { {
				{ "name", "Bend" },
				{ "samplers", { { { "input", rotationTime }, { "output", rotation } },
				                { { "input", stepTime }, { "output", step }, { "interpolation", "STEP" } } } },
				{ "channels", { { { "sampler", 0 }, { "target", { { "node", 3 }, { "path", "rotation" } } } },
				                { { "sampler", 1 }, { "target", { { "node", 0 }, { "path", "translation" } } } } } } } } },
			{ "buffers", { { { "uri", "skinned.bin" }, { "byteLength", buffer.size() } } } },
			{ "bufferViews", views },
			{ "accessors", accessors },
		};
		std::ofstream(dir / "skinned.bin", std::ios::binary).write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
		std::ofstream(dir / "skinned.gltf") << gltf.dump(1);
		return (dir / "skinned.gltf").generic_string();
	}
}

TEST_SUITE("Render")
{
	TEST_CASE("glTF skins and animations: import, instantiate, pose, skin matrices, save and copy")
	{
		TempDirectory dir;
		const std::string path = WriteSkinnedModel(dir.Path);

		// ---- Import ----
		ModelData data;
		std::string error;
		REQUIRE_MESSAGE(GltfImporter::Import(path, data, &error), error);
		REQUIRE(data.Nodes.size() == 4);   // Root, Mesh, Bone A, Bone B (parents first)
		REQUIRE(data.Skins.size() == 1);
		CHECK(data.Nodes[1].Skin == 0);
		CHECK(data.Skins[0].Joints == std::vector<int>{ 2, 3 });
		CHECK(data.Skins[0].InverseBind[1][3].y == doctest::Approx(-1.0f));
		const auto& skin = data.Meshes[0].Primitives[0].Geometry.Skin;
		REQUIRE(skin.size() == 3);
		CHECK(skin[2].Joints.x == 1u);
		CHECK(skin[1].Weights.x == doctest::Approx(1.0f));   // normalized
		REQUIRE(data.Animations.size() == 1);
		const ModelAnimation& clip = data.Animations[0];
		CHECK(clip.Name == "Bend");
		CHECK(clip.Duration == doctest::Approx(2.0f));
		REQUIRE(clip.Channels.size() == 2);
		CHECK(clip.Channels[0].Node == 3);
		CHECK(clip.Channels[0].Target == ModelAnimationChannel::Property::Rotation);
		CHECK(clip.Channels[1].Mode == ModelAnimationChannel::Interpolation::Step);

		// ---- Instantiate: an animator on the root, the skin on the mesh ----
		AssetManager assets(nullptr);
		Ref<Model> model = assets.LoadModel(path);
		REQUIRE(model);
		CHECK(model->Meshes[0][0].MeshAsset->GetSkinVertexCount() == 3);
		Scene scene;
		Entity root = InstantiateModel(scene, *model);
		REQUIRE(root.HasComponent<AnimatorComponent>());
		auto& animator = root.GetComponent<AnimatorComponent>();
		CHECK(animator.Clip == "Bend");
		REQUIRE(animator.Nodes.size() == 4);
		Entity mesh = scene.FindEntityByName("Mesh");
		Entity boneA = scene.FindEntityByName("Bone A");
		Entity boneB = scene.FindEntityByName("Bone B");
		Entity rootNode = scene.FindEntityByName("Root");   // the model's own root node, under the instance's root
		REQUIRE(mesh.HasComponent<SkinnedMeshComponent>());
		CHECK(mesh.GetComponent<SkinnedMeshComponent>().Joints == std::vector<uint64>{ boneA.GetUUID(), boneB.GetUUID() });

		// Bind pose: the skinning matrices change nothing.
		std::vector<glm::mat4> matrices;
		ModelAnimator::JointMatrices(scene, mesh, matrices);
		REQUIRE(matrices.size() == 2);
		CHECK(Near(glm::vec3(matrices[1] * glm::vec4(0, 2, 0, 1)), { 0, 2, 0 }));

		// ---- Pose: halfway through the turn; the STEP channel still holds its first key ----
		ModelAnimator::Sample(scene, animator, clip, 0.5f);
		const glm::quat half = boneB.GetTransform().GetRotationQuat();
		CHECK(glm::degrees(glm::angle(half)) == doctest::Approx(45.0f).epsilon(0.01));
		CHECK(Near(rootNode.GetTransform().Position, { 0, 0, 0 }));
		ModelAnimator::Sample(scene, animator, clip, 1.0f);
		ModelAnimator::JointMatrices(scene, mesh, matrices);
		// The tip (0, 2, 0), on Bone B, turned 90 degrees around the bone (at y = 1): (-1, 1, 0).
		CHECK(Near(glm::vec3(matrices[1] * glm::vec4(0, 2, 0, 1)), { -1, 1, 0 }, 1e-4f));
		CHECK(Near(glm::vec3(matrices[0] * glm::vec4(1, 0, 0, 1)), { 1, 0, 0 }, 1e-4f));   // Bone A did not move
		ModelAnimator::Sample(scene, animator, clip, 2.0f);
		CHECK(Near(rootNode.GetTransform().Position, { 2, 0, 0 }));

		// ---- Playing: started by Begin, looping past the end ----
		ModelAnimator::Begin(scene);
		CHECK(animator.Playing);
		for (int i = 0; i < 150; ++i) ModelAnimator::Update(scene, 1.0f / 60.0f);   // 2.5 s
		CHECK(animator.Time == doctest::Approx(0.5f).epsilon(0.02));
		animator.Loop = false;
		for (int i = 0; i < 120; ++i) ModelAnimator::Update(scene, 1.0f / 60.0f);
		CHECK_FALSE(animator.Playing);                 // stopped on the last pose
		CHECK(animator.Time == doctest::Approx(2.0f));

		// ---- Cross-fade: from Bend (Bone B at 90 degrees) to Back (Bone B straight) over 1 s ----
		{
			ModelAnimation back;
			back.Name = "Back";
			ModelAnimationChannel straight;
			straight.Node = 3;
			straight.Target = ModelAnimationChannel::Property::Rotation;
			straight.Times = { 0.0f };
			straight.Values = { glm::vec4(0, 0, 0, 1) };
			back.Channels.push_back(straight);
			back.Duration = 1.0f;
			auto clips = std::make_shared<std::vector<ModelAnimation>>(*animator.Clips);
			clips->push_back(back);
			animator.Clips = clips;
			animator.Loop = true;
			animator.Play("Bend");
			for (int i = 0; i < 60; ++i) ModelAnimator::Update(scene, 1.0f / 60.0f);   // Bone B turned 90 degrees
			CHECK(glm::degrees(glm::angle(boneB.GetTransform().GetRotationQuat())) == doctest::Approx(90.0f).epsilon(0.02));
			animator.CrossFade("Back", 1.0f);
			for (int i = 0; i < 30; ++i) ModelAnimator::Update(scene, 1.0f / 60.0f);   // halfway
			CHECK(animator.Fade == doctest::Approx(0.5f).epsilon(0.02));
			CHECK(glm::degrees(glm::angle(boneB.GetTransform().GetRotationQuat())) == doctest::Approx(45.0f).epsilon(0.05));
			for (int i = 0; i < 40; ++i) ModelAnimator::Update(scene, 1.0f / 60.0f);   // done
			CHECK(animator.FadeFrom.empty());
			CHECK(glm::degrees(glm::angle(boneB.GetTransform().GetRotationQuat())) < 0.5f);
			// Play (not CrossFade) jumps at once.
			animator.Play("Bend");
			CHECK(animator.FadeFrom.empty());
			animator.Loop = false;
		}

		// ---- Save / load (the clips come back through the context) and copies ----
		SceneSerializerContext context;
		context.LoadClips = [&](const std::string& p) -> std::shared_ptr<const std::vector<ModelAnimation>>
		{
			Ref<Model> m = assets.LoadModel(p);
			return m ? std::shared_ptr<const std::vector<ModelAnimation>>(m, &m->Animations) : nullptr;
		};
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, context), context));
		Entity loadedRoot = loaded.FindEntityByName(root.GetName());
		REQUIRE(loadedRoot.HasComponent<AnimatorComponent>());
		const auto& loadedAnimator = loadedRoot.GetComponent<AnimatorComponent>();
		CHECK(loadedAnimator.Nodes == animator.Nodes);
		CHECK(loadedAnimator.Loop == false);
		REQUIRE(ModelAnimator::FindClip(loadedAnimator));
		CHECK(ModelAnimator::FindClip(loadedAnimator)->Name == "Bend");
		const auto& loadedSkin = loaded.FindEntityByName("Mesh").GetComponent<SkinnedMeshComponent>();
		CHECK(loadedSkin.Joints == mesh.GetComponent<SkinnedMeshComponent>().Joints);
		CHECK(loadedSkin.InverseBind[1][3].y == doctest::Approx(-1.0f));

		// A copy's animator and skin point at the copy's own bones.
		Entity copy = SceneSerializer::Duplicate(scene, root, context);
		REQUIRE(copy);
		const auto& copyAnimator = copy.GetComponent<AnimatorComponent>();
		REQUIRE(copyAnimator.Nodes.size() == 4);
		for (size_t i = 0; i < 4; ++i)
		{
			CHECK(copyAnimator.Nodes[i] != animator.Nodes[i]);
			Entity node = scene.FindEntityByUUID(copyAnimator.Nodes[i]);
			REQUIRE(node);
			bool inCopy = false;
			for (Entity e = node; e; e = e.GetParent()) inCopy = inCopy || e == copy;
			CHECK(inCopy);
		}
	}
}
