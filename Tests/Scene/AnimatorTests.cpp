#include <chrono>
#include <cmath>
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
#include <Scene/Physics.h>
#include <Scene/SceneSerializer.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::Tests;

namespace
{
	using Property = ModelAnimationChannel::Property;

	ModelAnimationChannel Turn(int node, std::vector<float> times, std::vector<float> degrees)
	{
		ModelAnimationChannel channel;
		channel.Node = node;
		channel.Target = Property::Rotation;
		channel.Times = std::move(times);
		for (float d : degrees)
		{
			const glm::quat q = glm::angleAxis(glm::radians(d), glm::vec3(0, 0, 1));
			channel.Values.push_back({ q.x, q.y, q.z, q.w });
		}
		return channel;
	}
	ModelAnimationChannel Move(int node, std::vector<float> times, std::vector<float> xs)
	{
		ModelAnimationChannel channel;
		channel.Node = node;
		channel.Target = Property::Translation;
		channel.Times = std::move(times);
		for (float x : xs) channel.Values.push_back({ x, 0, 0, 0 });
		return channel;
	}
	ModelAnimation Clip(const char* name, float duration, std::vector<ModelAnimationChannel> channels)
	{
		ModelAnimation clip;
		clip.Name = name;
		clip.Duration = duration;
		clip.Channels = std::move(channels);
		return clip;
	}

	// Hips -> { Leg, Chest -> Arm }, and a face with two shapes under Chest.
	struct Puppet
	{
		Scene World;
		Entity Root, Hips, Leg, Chest, Arm, Face;
		AnimatorComponent& Animator() { return Root.GetComponent<AnimatorComponent>(); }

		explicit Puppet(std::vector<ModelAnimation> clips)
		{
			Root = World.CreateEntity("Puppet");
			Hips = World.CreateEntity("Hips", Root);
			Leg = World.CreateEntity("Leg", Hips);
			Chest = World.CreateEntity("Chest", Hips);
			Arm = World.CreateEntity("Arm", Chest);
			Face = World.CreateEntity("Face", Chest);
			Face.AddComponent<MorphTargetsComponent>().Weights = { 0.0f, 0.0f };
			auto& animator = Root.AddComponent<AnimatorComponent>();
			for (Entity e : { Hips, Leg, Chest, Arm, Face }) animator.Nodes.push_back(e.GetUUID());
			animator.Clips = std::make_shared<std::vector<ModelAnimation>>(std::move(clips));
		}
		void Run(float seconds) { for (int i = 0; i < static_cast<int>(std::lround(seconds * 100.0f)); ++i) ModelAnimator::Update(World, 0.01f); }
		static float Degrees(Entity e) { const glm::quat q = e.GetTransform().GetRotationQuat(); return glm::degrees(2.0f * std::atan2(q.z, q.w)); }
	};
	enum { kHips, kLeg, kChest, kArm, kFace };
}

TEST_SUITE("Animator")
{
	TEST_CASE("Blend trees: each clip's share along one parameter, and in the plane of two")
	{
		AnimatorBlendTree line;
		line.Clips = { { "Run", 4.0f }, { "Idle", 0.0f }, { "Walk", 1.0f } };   // in any order
		CHECK(ModelAnimator::BlendWeights(line, -3.0f, 0) == std::vector<float>{ 0, 1, 0 });
		CHECK(ModelAnimator::BlendWeights(line, 9.0f, 0) == std::vector<float>{ 1, 0, 0 });
		const auto half = ModelAnimator::BlendWeights(line, 2.5f, 0);
		CHECK(half[0] == doctest::Approx(0.5f));
		CHECK(half[1] == 0.0f);
		CHECK(half[2] == doctest::Approx(0.5f));
		CHECK(ModelAnimator::BlendWeights({}, 1, 1).empty());

		AnimatorBlendTree plane;
		plane.ParameterY = "Forward";
		plane.Clips = { { "Idle", 0, 0 }, { "Forward", 0, 1 }, { "Back", 0, -1 }, { "Left", -1, 0 }, { "Right", 1, 0 } };
		for (size_t i = 0; i < plane.Clips.size(); ++i)
		{
			const auto at = ModelAnimator::BlendWeights(plane, plane.Clips[i].X, plane.Clips[i].Y);
			for (size_t k = 0; k < at.size(); ++k) CHECK(at[k] == doctest::Approx(k == i ? 1.0f : 0.0f));
		}
		const auto diagonal = ModelAnimator::BlendWeights(plane, 0.5f, 0.5f);
		CHECK(diagonal[1] == doctest::Approx(diagonal[4]));
		CHECK(diagonal[1] > 0.2f);
		CHECK(diagonal[2] == doctest::Approx(0.0f));
		float sum = 0;
		for (float w : diagonal) sum += w;
		CHECK(sum == doctest::Approx(1.0f));
	}

	TEST_CASE("A blend tree plays its clips in step, and goes on from where it was when they change")
	{
		// The leg goes 0 -> 20 degrees in a 1 s walk, 0 -> 60 in a 0.5 s run.
		Puppet p({ Clip("Walk", 1.0f, { Turn(kLeg, { 0, 1 }, { 0, 20 }) }), Clip("Run", 0.5f, { Turn(kLeg, { 0, 0.5f }, { 0, 60 }) }) });
		auto& animator = p.Animator();
		AnimatorBlendTree tree;
		tree.Name = "Locomotion";
		tree.Clips = { { "Walk", 1.0f }, { "Run", 3.0f } };
		animator.BlendTrees.push_back(tree);
		animator.Clip = "Locomotion";
		animator.SetFloat("Speed", 2.0f);
		CHECK(ModelAnimator::HasMotion(animator, "Locomotion"));
		CHECK(ModelAnimator::MotionLength(animator, "Locomotion") == doctest::Approx(0.75f));
		ModelAnimator::Begin(p.World);
		CHECK(animator.Playing);
		p.Run(0.375f + 0.005f);                                     // half a cycle: 10 and 30 degrees
		CHECK(Puppet::Degrees(p.Leg) == doctest::Approx(20.0f).epsilon(0.05));
		const float phase = animator.Time / animator.Length;
		animator.SetFloat("Speed", 1.0f);                           // all walk: the same point of the cycle
		ModelAnimator::Update(p.World, 0.0f);
		CHECK(animator.Length == doctest::Approx(1.0f));
		CHECK(animator.Time / animator.Length == doctest::Approx(phase));
		CHECK(Puppet::Degrees(p.Leg) == doctest::Approx(20.0f * phase).epsilon(0.02));

		// Cross-fade from a tree to a clip, as between two clips.
		animator.CrossFade("Run", 0.4f);
		p.Run(0.2f);
		CHECK(animator.Fade == doctest::Approx(0.5f).epsilon(0.05));
		p.Run(0.25f);
		CHECK(animator.FadeFrom.empty());
	}

	TEST_CASE("Layers: from one bone on, by weight, coming in and leaving; additive ones add up")
	{
		Puppet p({ Clip("Walk", 1.0f, { Turn(kLeg, { 0 }, { 10 }), Turn(kArm, { 0 }, { 20 }), Move(kHips, { 0 }, { 3 }) }),
			Clip("Wave", 1.0f, { Turn(kArm, { 0 }, { 80 }), Turn(kLeg, { 0 }, { 50 }), Turn(kChest, { 0 }, { 30 }) }),
			Clip("Lean", 1.0f, { Turn(kArm, { 0, 0.01f }, { 5, 15 }) }) });
		auto& animator = p.Animator();
		animator.Clip = "Walk";
		AnimatorLayer wave;
		wave.Name = "Upper";
		wave.Motion = "Wave";
		wave.Mask = "Chest";
		animator.Layers.push_back(wave);
		ModelAnimator::Begin(p.World);
		p.Run(0.1f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(20.0f));    // not started: the walk alone

		REQUIRE(animator.PlayLayer("Upper", {}, 0.5f));
		CHECK_FALSE(animator.PlayLayer("None"));
		p.Run(0.25f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(50.0f).epsilon(0.05));     // halfway in
		p.Run(0.4f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(80.0f));
		CHECK(Puppet::Degrees(p.Chest) == doctest::Approx(30.0f));
		CHECK(Puppet::Degrees(p.Leg) == doctest::Approx(10.0f));    // outside the mask: the walk's
		CHECK(p.Hips.GetTransform().Position.x == doctest::Approx(3.0f));
		animator.FindLayer("Upper")->Weight = 0.5f;
		p.Run(0.02f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(50.0f));
		CHECK(Puppet::Degrees(p.Chest) == doctest::Approx(15.0f));  // over the rest pose, frame after frame the same
		p.Run(0.5f);
		CHECK(Puppet::Degrees(p.Chest) == doctest::Approx(15.0f));

		animator.StopLayer("Upper", 0.2f);
		p.Run(0.3f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(20.0f));
		CHECK(Puppet::Degrees(p.Chest) == doctest::Approx(0.0f));   // back to rest: the walk does not move it

		// Additive: what Lean changes since its first frame (10 degrees), over the walk's 20.
		AnimatorLayer lean;
		lean.Name = "Lean";
		lean.Motion = "Lean";
		lean.Additive = true;
		animator.Layers.push_back(lean);
		animator.PlayLayer("Lean", {}, 0.0f);
		p.Run(0.1f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(30.0f));
		p.Run(0.3f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(30.0f));    // not piling up

		// A layer that does not loop ends by itself.
		animator.FindLayer("Lean")->Loop = false;
		animator.PlayLayer("Lean", {}, 0.1f);
		p.Run(1.3f);
		CHECK_FALSE(animator.FindLayer("Lean")->Playing);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(20.0f));
	}

	TEST_CASE("Faces: morph weights animate, blend, and layers play them alone; all of it is saved")
	{
		ModelAnimationChannel talk;
		talk.Node = kFace;
		talk.Target = Property::Weights;
		talk.Times = { 0, 1 };
		talk.Weights = { 0, 1,  1, 0 };                             // two targets per key
		Puppet p({ Clip("Walk", 1.0f, { Turn(kLeg, { 0 }, { 10 }) }), Clip("Talk", 1.0f, { talk }) });
		auto& animator = p.Animator();
		animator.Clip = "Walk";
		AnimatorLayer face;
		face.Name = "Face";
		face.Motion = "Talk";
		face.PlayOnStart = true;
		face.Loop = false;
		animator.Layers.push_back(face);
		ModelAnimator::Begin(p.World);
		p.Run(0.25f);
		const auto& weights = p.Face.GetComponent<MorphTargetsComponent>().Weights;
		CHECK(weights[0] == doctest::Approx(0.25f));
		CHECK(weights[1] == doctest::Approx(0.75f));

		AnimatorBlendTree tree;
		tree.Name = "Plane";
		tree.ParameterY = "Side";
		tree.Clips = { { "Walk", 0.5f, -1.0f } };
		animator.BlendTrees.push_back(tree);
		animator.SetFloat("Speed", 2.5f);
		animator.Layers[0].Mask = "Chest";
		animator.Layers[0].Additive = true;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(p.World, {}), {}));
		const auto& copy = loaded.FindEntityByName("Puppet").GetComponent<AnimatorComponent>();
		REQUIRE(copy.Layers.size() == 1);
		CHECK(copy.Layers[0].Motion == "Talk");
		CHECK(copy.Layers[0].Mask == "Chest");
		CHECK(copy.Layers[0].Additive);
		CHECK_FALSE(copy.Layers[0].Loop);
		REQUIRE(copy.BlendTrees.size() == 1);
		CHECK(copy.BlendTrees[0].ParameterY == "Side");
		REQUIRE(copy.BlendTrees[0].Clips.size() == 1);
		CHECK(copy.BlendTrees[0].Clips[0].Y == doctest::Approx(-1.0f));
		CHECK(copy.GetFloat("Speed") == doctest::Approx(2.5f));
		CHECK(loaded.FindEntityByName("Face").GetComponent<MorphTargetsComponent>().Weights.size() == 2);
	}

	TEST_CASE("State machine: entry, conditions, triggers, exit times, any state, going there by hand")
	{
		Puppet p({ Clip("Stand", 1.0f, { Turn(kArm, { 0 }, { 0 }) }), Clip("Walk", 1.0f, { Turn(kArm, { 0 }, { 40 }) }), Clip("Jump", 0.5f, { Turn(kArm, { 0 }, { 90 }) }), Clip("Fall", 1.0f, { Turn(kArm, { 0 }, { -60 }) }) });
		auto& a = p.Animator();
		using Test = AnimatorCondition::Test;
		a.States = { { "Walking", "Walk" }, { "Standing", "Stand" }, { "Jumping", "Jump", 1.0f, false }, { "Falling", "Fall" } };
		a.EntryState = "Standing";
		auto link = [&](const char* from, const char* to, std::vector<AnimatorCondition> conditions, float duration = 0.0f, float exit = -1.0f)
		{
			a.Transitions.push_back({ from, to, std::move(conditions), duration, exit });
		};
		link("Standing", "Walking", { { "Speed", Test::Greater, 0.1f } }, 0.2f);
		link("Walking", "Standing", { { "Speed", Test::Less, 0.1f } }, 0.2f);
		link("Standing", "Jumping", { { "Jump", Test::Trigger } });
		link("Walking", "Jumping", { { "Jump", Test::Trigger }, { "Tired", Test::Off } });
		link("Jumping", "Standing", {}, 0.0f, 1.0f);
		link("", "Falling", { { "InAir", Test::On } });
		link("Falling", "Standing", { { "InAir", Test::Off } });
		link("Falling", "Jumping", {});                                   // nothing to wait for: never taken

		ModelAnimator::Begin(p.World);
		p.Run(0.05f);
		CHECK(a.IsIn("Standing"));
		a.SetFloat("Speed", 2.0f);
		p.Run(0.11f);                                                       // half of the 0.2 s cross-fade
		CHECK(a.IsIn("Walking"));
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(22.0f).epsilon(0.08));
		p.Run(0.2f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(40.0f));

		// A fade cut short goes on from where it was, without a jump.
		a.SetFloat("Speed", 0.0f);
		p.Run(0.10f);
		const float halfway = Puppet::Degrees(p.Arm);
		CHECK(halfway > 15.0f);
		a.SetFloat("Speed", 2.0f);
		p.Run(0.01f);
		CHECK(a.IsIn("Walking"));
		CHECK(std::abs(Puppet::Degrees(p.Arm) - halfway) < 4.0f);
		p.Run(0.3f);
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(40.0f));

		// A trigger waits for all its conditions, then is used up.
		a.SetBool("Tired", true);
		a.SetTrigger("Jump");
		p.Run(0.1f);
		CHECK(a.IsIn("Walking"));
		CHECK(a.GetBool("Jump"));
		a.SetBool("Tired", false);
		p.Run(0.02f);
		CHECK(a.IsIn("Jumping"));
		CHECK_FALSE(a.GetBool("Jump"));
		p.Run(0.40f);
		CHECK(a.IsIn("Jumping"));                                           // until its end
		p.Run(0.12f);
		CHECK_FALSE(a.IsIn("Jumping"));

		// From any state, but not into itself over and over.
		a.SetBool("InAir", true);
		p.Run(0.3f);
		CHECK(a.IsIn("Falling"));
		CHECK(a.Time > 0.25f);
		a.SetBool("InAir", false);
		a.SetFloat("Speed", 0.0f);
		p.Run(0.05f);
		CHECK(a.IsIn("Standing"));

		a.GoTo("Jumping", 0.0f);
		p.Run(0.05f);
		CHECK(a.IsIn("Jumping"));
		a.Play("Walk");                                                     // by hand: the states no longer decide
		p.Run(1.5f);
		CHECK(a.State.empty());
		CHECK(Puppet::Degrees(p.Arm) == doctest::Approx(40.0f));
		a.Play();                                                           // back to the entry
		p.Run(0.02f);
		CHECK(a.IsIn("Standing"));
		a.Stop();
		a.SetFloat("Speed", 2.0f);
		p.Run(0.1f);
		CHECK(a.State.empty());

		// Looping: an exit time comes back each time around, and waits for its condition.
		a.Transitions.clear();
		link("Standing", "Walking", { { "Go", Test::On } }, 0.0f, 0.5f);
		a.Play();
		p.Run(0.7f);
		a.SetBool("Go", true);                                              // past the middle: next time around
		p.Run(0.5f);
		CHECK(a.IsIn("Standing"));
		p.Run(0.4f);
		CHECK(a.IsIn("Walking"));

		Scene loaded;
		a.States[0].Position = { 12, -34 };
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(p.World, {}), {}));
		const auto& copy = loaded.FindEntityByName("Puppet").GetComponent<AnimatorComponent>();
		REQUIRE(copy.States.size() == 4);
		CHECK(copy.EntryState == "Standing");
		CHECK(copy.States[0].Position == glm::vec2(12, -34));
		CHECK_FALSE(copy.States[2].Loop);
		REQUIRE(copy.Transitions.size() == 1);
		CHECK(copy.Transitions[0].ExitTime == doctest::Approx(0.5f));
		REQUIRE(copy.Transitions[0].Conditions.size() == 1);
		CHECK(copy.Transitions[0].Conditions[0].Parameter == "Go");
		CHECK(copy.Transitions[0].Conditions[0].Is == Test::On);
	}

	TEST_CASE("glTF: 8 joints a vertex, sparse morph targets with names, weight animations")
	{
		TempDirectory dir;
		std::vector<uint8> buffer;
		nlohmann::json views = nlohmann::json::array(), accessors = nlohmann::json::array();
		auto view = [&](const void* data, size_t size)
		{
			while (buffer.size() % 4) buffer.push_back(0);
			views.push_back({ { "buffer", 0 }, { "byteOffset", buffer.size() }, { "byteLength", size } });
			buffer.insert(buffer.end(), static_cast<const uint8*>(data), static_cast<const uint8*>(data) + size);
			return views.size() - 1;
		};
		auto add = [&](const void* data, size_t size, int componentType, size_t count, const char* type)
		{
			accessors.push_back({ { "bufferView", view(data, size) }, { "componentType", componentType }, { "count", count }, { "type", type } });
			return accessors.size() - 1;
		};
		const float positions[] = { 0, 0, 0,  1, 0, 0,  0, 1, 0 };
		const uint8 joints0[] = { 0, 1, 2, 3,  0, 0, 0, 0,  5, 0, 0, 0 }, joints1[] = { 4, 5, 6, 7,  0, 0, 0, 0,  0, 0, 0, 0 };
		const float weights0[] = { 1, 1, 1, 1,  1, 0, 0, 0,  1, 0, 0, 0 }, weights1[] = { 1, 1, 1, 3,  0, 0, 0, 0,  0, 0, 0, 0 };
		const uint16 moved[] = { 2 };
		const float by[] = { 0, 0, 0.5f };
		const float times[] = { 0, 1 }, shape[] = { 0, 1,  1, 0 };
		const size_t position = add(positions, sizeof(positions), 5126, 3, "VEC3");
		const size_t j0 = add(joints0, sizeof(joints0), 5121, 3, "VEC4"), w0 = add(weights0, sizeof(weights0), 5126, 3, "VEC4");
		const size_t j1 = add(joints1, sizeof(joints1), 5121, 3, "VEC4"), w1 = add(weights1, sizeof(weights1), 5126, 3, "VEC4");
		const size_t time = add(times, sizeof(times), 5126, 2, "SCALAR"), values = add(shape, sizeof(shape), 5126, 4, "SCALAR");
		const size_t index = view(moved, sizeof(moved)), value = view(by, sizeof(by));
		accessors.push_back({ { "componentType", 5126 }, { "count", 3 }, { "type", "VEC3" }, { "sparse", { { "count", 1 },
			{ "indices", { { "bufferView", index }, { "componentType", 5123 } } }, { "values", { { "bufferView", value } } } } } });
		const size_t sparse = accessors.size() - 1;
		accessors.push_back({ { "componentType", 5126 }, { "count", 3 }, { "type", "VEC3" } });   // no data at all: nothing moves
		const size_t still = accessors.size() - 1;

		nlohmann::json nodes = { { { "name", "Mesh" }, { "mesh", 0 }, { "skin", 0 } } }, joints = nlohmann::json::array(), roots = { 0 };
		for (int i = 0; i < 8; ++i) { nodes.push_back({ { "name", "Bone " + std::to_string(i) } }); joints.push_back(i + 1); roots.push_back(i + 1); }
		nlohmann::json gltf = {
			{ "asset", { { "version", "2.0" } } }, { "scene", 0 }, { "scenes", { { { "nodes", roots } } } }, { "nodes", nodes },
			{ "skins", { { { "joints", joints } } } },
			{ "meshes", { { { "weights", { 0.25, 0 } }, { "extras", { { "targetNames", { "Smile", "Blink" } } } },
				{ "primitives", { { { "attributes", { { "POSITION", position }, { "JOINTS_0", j0 }, { "WEIGHTS_0", w0 }, { "JOINTS_1", j1 }, { "WEIGHTS_1", w1 } } },
					{ "targets", { { { "POSITION", sparse } }, { { "POSITION", still } } } } } } } } } },
			{ "animations", { { { "name", "Talk" }, { "samplers", { { { "input", time }, { "output", values } } } },
				{ "channels", { { { "sampler", 0 }, { "target", { { "node", 0 }, { "path", "weights" } } } } } } } } },
			{ "buffers", { { { "uri", "m.bin" }, { "byteLength", buffer.size() } } } }, { "bufferViews", views }, { "accessors", accessors } };
		std::ofstream(dir.Path / "m.bin", std::ios::binary).write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
		std::ofstream(dir.Path / "m.gltf") << gltf.dump(1);
		const std::string path = (dir.Path / "m.gltf").generic_string();

		ModelData data;
		std::string error;
		REQUIRE_MESSAGE(GltfImporter::Import(path, data, &error), error);
		const MeshData& mesh = data.Meshes.at(0).Primitives.at(0).Geometry;
		REQUIRE(mesh.SkinPerVertex == 2);
		REQUIRE(mesh.Skin.size() == 6);
		CHECK(mesh.Skin[0].Joints.x == 7u);                          // the strongest pull first
		CHECK(mesh.Skin[0].Weights.x == doctest::Approx(0.3f));
		CHECK(mesh.Skin[1].Weights.w == doctest::Approx(0.1f));
		CHECK(mesh.Skin[4].Joints.x == 5u);
		CHECK(mesh.Skin[4].Weights.x == doctest::Approx(1.0f));
		CHECK(mesh.Skin[5].Weights.x == 0.0f);
		REQUIRE(mesh.Morphs.size() == 2);
		CHECK(mesh.Morphs[0].Name == "Smile");
		CHECK(Near(mesh.Morphs[0].Positions[2], { 0, 0, 0.5f }));
		CHECK(Near(mesh.Morphs[0].Positions[1], { 0, 0, 0 }));
		CHECK(mesh.Morphs[0].Normals[0].y < -0.1f);                  // not in the file: the moved shape's
		REQUIRE(data.Animations.size() == 1);
		CHECK(data.Animations[0].Channels.at(0).Weights == std::vector<float>{ 0, 1, 1, 0 });

		AssetManager assets(nullptr);
		Ref<Model> model = assets.LoadModel(path);
		REQUIRE(model);
		CHECK(model->Meshes[0][0].MeshAsset->GetSkinVertexCount() == 3);
		Scene scene;
		Entity root = InstantiateModel(scene, *model);
		const auto& morph = scene.FindEntityByName("Mesh").GetComponent<MorphTargetsComponent>();
		REQUIRE(morph.Weights.size() == 2);
		CHECK(morph.Weights[0] == doctest::Approx(0.25f));
		ModelAnimator::Sample(scene, root.GetComponent<AnimatorComponent>(), data.Animations[0], 0.5f);
		CHECK(morph.Weights[0] == doctest::Approx(0.5f));
		CHECK(morph.Weights[1] == doctest::Approx(0.5f));
	}
}

TEST_SUITE("Scene")
{
	TEST_CASE("Entities are found by id after others come, go, and change theirs")
	{
		Scene scene;
		std::vector<Entity> entities;
		for (int i = 0; i < 50; ++i) entities.push_back(scene.CreateEntity("E" + std::to_string(i)));
		for (Entity e : entities) CHECK(scene.FindEntityByUUID(e.GetUUID()) == e);
		const uint64 gone = entities[10].GetUUID();
		scene.DestroyEntity(entities[10]);
		scene.FlushDestroyed();
		CHECK_FALSE(scene.FindEntityByUUID(gone));
		Entity reused = scene.CreateEntity("New");   // takes the slot of the one destroyed
		CHECK_FALSE(scene.FindEntityByUUID(gone));
		CHECK(scene.FindEntityByUUID(reused.GetUUID()) == reused);
		const uint64 before = entities[20].GetUUID();
		entities[20].GetComponent<IDComponent>().ID = decltype(IDComponent::ID)(777);
		CHECK(scene.FindEntityByUUID(777) == entities[20]);
		CHECK_FALSE(scene.FindEntityByUUID(before));
		scene.Clear();
		CHECK_FALSE(scene.FindEntityByUUID(777));
	}
}

TEST_SUITE("Animator in the world")
{
	TEST_CASE("Events: once each time around, at both ends, backwards, and from the main clip of a blend")
	{
		Puppet p({ Clip("Walk", 1.0f, { Turn(kLeg, { 0, 1 }, { 0, 20 }) }), Clip("Run", 0.5f, { Turn(kLeg, { 0, 0.5f }, { 0, 60 }) }) });
		auto& animator = p.Animator();
		animator.Events = { { "Walk", 0.0f, "left" }, { "Walk", 0.5f, "right" }, { "Walk", 1.0f, "end" }, { "Run", 0.5f, "run" } };
		auto count = [&](float seconds, const char* name)
		{
			int n = 0;
			for (int i = 0; i < static_cast<int>(std::lround(seconds * 100.0f)); ++i)
			{
				ModelAnimator::Update(p.World, 0.01f);
				for (const std::string& fired : animator.Fired) n += fired == name;
			}
			return n;
		};
		animator.Clip = "Walk";
		ModelAnimator::Begin(p.World);
		CHECK(count(3.0f, "right") == 3);
		ModelAnimator::Begin(p.World);
		CHECK(count(3.0f, "left") == 3);      // 0, 1 and 2 seconds, not 3
		animator.Loop = false;
		ModelAnimator::Begin(p.World);
		CHECK(count(2.0f, "end") == 1);       // where it stops
		ModelAnimator::Begin(p.World);
		CHECK(count(2.0f, "left") == 1);
		animator.Loop = true;
		animator.Speed = -1.0f;
		ModelAnimator::Begin(p.World);
		CHECK(count(2.5f, "right") >= 2);
		animator.Speed = 1.0f;

		AnimatorBlendTree tree;
		tree.Name = "Move";
		tree.Clips = { { "Walk", 1.0f }, { "Run", 2.0f } };
		animator.BlendTrees.push_back(tree);
		animator.Clip = "Move";
		animator.SetFloat("Speed", 1.9f);
		ModelAnimator::Begin(p.World);
		CHECK(count(1.0f, "run") >= 1);
		CHECK(count(1.0f, "right") == 0);
	}

	TEST_CASE("Curves: values and turns follow their tangents, not a straight line")
	{
		ModelAnimationChannel move = Move(kHips, { 0, 2 }, { 0, 1 });
		move.Mode = ModelAnimationChannel::Interpolation::Cubic;
		move.TangentsIn = { glm::vec4(0), glm::vec4(0) };          // slow at both ends
		move.TangentsOut = { glm::vec4(0), glm::vec4(0) };
		ModelAnimationChannel turn = Turn(kLeg, { 0, 1 }, { 0, 90 });
		turn.Mode = ModelAnimationChannel::Interpolation::Cubic;
		turn.TangentsIn = turn.TangentsOut = { glm::vec4(0), glm::vec4(0) };
		Puppet p({ Clip("Ease", 2.0f, { move, turn }) });
		auto& animator = p.Animator();
		ModelAnimator::Sample(p.World, animator, (*animator.Clips)[0], 0.5f);
		CHECK(p.Hips.GetTransform().Position.x == doctest::Approx(0.15625f));   // 3t^2 - 2t^3 at a quarter
		CHECK(Puppet::Degrees(p.Leg) == doctest::Approx(45.0f).epsilon(0.01));
		const_cast<ModelAnimationChannel&>((*animator.Clips)[0].Channels[0]).TangentsOut[0] = glm::vec4(1.0f);   // leaves at 1 m/s
		ModelAnimator::Sample(p.World, animator, (*animator.Clips)[0], 0.5f);
		CHECK(p.Hips.GetTransform().Position.x == doctest::Approx(0.15625f + 2.0f * 0.140625f));
		ModelAnimator::Sample(p.World, animator, (*animator.Clips)[0], 2.0f);
		CHECK(p.Hips.GetTransform().Position.x == doctest::Approx(1.0f));
	}

	TEST_CASE("Root motion: the entity goes where the clip walks, turned and around the loop")
	{
		// The hips go 2 metres along x in a second, sway up, and jump back when the clip starts again.
		Puppet p({ Clip("Walk", 1.0f, { Move(kHips, { 0, 1 }, { 0.5f, 2.5f }) }), Clip("Stand", 1.0f, { Move(kHips, { 0 }, { 0.5f }) }) });
		auto& animator = p.Animator();
		animator.RootMotion = true;
		animator.Clip = "Walk";
		p.Root.GetTransform().Rotation.y = glm::radians(90.0f);   // its x is the world's -z
		p.Root.GetTransform().Scale = glm::vec3(2.0f);
		ModelAnimator::Begin(p.World);
		p.Run(2.5f);
		CHECK(Near(p.Root.GetTransform().Position, glm::vec3(0.0f, 0.0f, -10.0f), 0.05f));   // 5 m, at twice the size
		CHECK(p.Hips.GetTransform().Position.x == doctest::Approx(0.5f).epsilon(0.01));      // the bone stays over it
		// Fading to a stop: less and less.
		animator.CrossFade("Stand", 0.5f);
		const float before = p.Root.GetTransform().Position.z;
		p.Run(1.0f);
		CHECK(before - p.Root.GetTransform().Position.z == doctest::Approx(1.0f).epsilon(0.1));   // half of 0.5 s at 4 m/s
		const float stopped = p.Root.GetTransform().Position.z;
		p.Run(0.5f);
		CHECK(p.Root.GetTransform().Position.z == doctest::Approx(stopped));
		// Off: the bone moves, the entity does not.
		animator.RootMotion = false;
		animator.Play("Walk");
		p.Run(0.5f);
		CHECK(p.Root.GetTransform().Position.z == doctest::Approx(stopped));
		CHECK(p.Hips.GetTransform().Position.x == doctest::Approx(1.5f).epsilon(0.05));
	}

	TEST_CASE("Root motion with turns: a curved walk turns the entity, the bone keeps its lean")
	{
		// A quarter turn to the left in a second, walking 1 m forward (+z) all along; leaning 10 degrees.
		ModelAnimationChannel turn;
		turn.Node = kHips;
		turn.Target = Property::Rotation;
		turn.Times = { 0, 0.5f, 1 };
		for (float degrees : { 0.0f, 45.0f, 90.0f })
		{
			const glm::quat q = glm::angleAxis(glm::radians(degrees), glm::vec3(0, 1, 0)) * glm::angleAxis(glm::radians(10.0f), glm::vec3(0, 0, 1));
			turn.Values.push_back({ q.x, q.y, q.z, q.w });
		}
		ModelAnimationChannel move;
		move.Node = kHips;
		move.Target = Property::Translation;
		move.Times = { 0, 1 };
		move.Values = { { 0, 1, 0, 0 }, { 0, 1, 1, 0 } };
		Puppet p({ Clip("Curve", 1.0f, { turn, move }) });
		auto& animator = p.Animator();
		animator.RootMotion = true;
		animator.RootMotionTurns = true;
		animator.Loop = false;
		ModelAnimator::Begin(p.World);
		p.Run(1.2f);
		const glm::vec3 forward = p.Root.GetTransform().GetRotationQuat() * glm::vec3(0, 0, 1);
		CHECK(glm::degrees(std::atan2(forward.x, forward.z)) == doctest::Approx(90.0f).epsilon(0.02));
		// The bone: its lean only, back where it started along the ground.
		const glm::vec3 side = p.Hips.GetTransform().GetRotationQuat() * glm::vec3(0, 0, 1);
		CHECK(std::abs(std::atan2(side.x, side.z)) < 0.02f);
		CHECK(Near(p.Hips.GetTransform().Position, glm::vec3(0.0f, 1.0f, 0.0f), 0.01f));
		// The entity goes where the clip takes the bone (here straight on, while turning).
		CHECK(Near(p.Root.GetTransform().Position, glm::vec3(0.0f, 0.0f, 1.0f), 0.01f));
		CHECK(animator.RootTurn == doctest::Approx(0.0f));               // stopped

		// A path along an arc, keyed every tenth of it: the entity follows the arc.
		ModelAnimationChannel arc;
		arc.Node = kHips;
		arc.Target = Property::Translation;
		for (int i = 0; i <= 10; ++i)
		{
			const float a = 1.5707963f * static_cast<float>(i) / 10.0f;
			arc.Times.push_back(static_cast<float>(i) / 10.0f);
			arc.Values.push_back({ 1.0f - std::cos(a), 1.0f, std::sin(a), 0.0f });   // a 1 m radius, to the left
		}
		Puppet c({ Clip("Arc", 1.0f, { turn, arc }) });
		c.Animator().RootMotion = c.Animator().RootMotionTurns = true;
		c.Animator().Loop = false;
		ModelAnimator::Begin(c.World);
		c.Run(1.2f);
		CHECK(Near(c.Root.GetTransform().Position, glm::vec3(1.0f, 0.0f, 1.0f), 0.03f));

		// Without turns: the bone turns, the entity only moves straight.
		Puppet q({ Clip("Curve", 1.0f, { turn, move }) });
		q.Animator().RootMotion = true;
		q.Animator().Loop = false;
		ModelAnimator::Begin(q.World);
		q.Run(1.2f);
		CHECK(Near(q.Root.GetTransform().Position, glm::vec3(0.0f, 0.0f, 1.0f), 0.01f));
		const glm::vec3 bone = q.Hips.GetTransform().GetRotationQuat() * glm::vec3(0, 0, 1);
		CHECK(glm::degrees(std::atan2(bone.x, bone.z)) == doctest::Approx(90.0f).epsilon(0.02));
	}

	TEST_CASE("IK: feet on uneven ground, a hand on a target, a head that follows; nothing piles up")
	{
		Scene scene;
		Entity root = scene.CreateEntity("Man");
		Entity hips = scene.CreateEntity("Hips", root);
		hips.GetTransform().Position = { 0.0f, 1.0f, 0.0f };
		AnimatorComponent animator;
		animator.Nodes.push_back(hips.GetUUID());
		auto limb = [&](const char* name, float x, float y, Entity parent, const glm::vec3& first, const glm::vec3& second)
		{
			Entity a = scene.CreateEntity(std::string("Upper") + name, parent);
			a.GetTransform().Position = { x, y, 0.0f };
			Entity b = scene.CreateEntity(std::string("Lower") + name, a);
			b.GetTransform().Position = first;
			Entity c = scene.CreateEntity(name, b);
			c.GetTransform().Position = second;
			for (Entity e : { a, b, c }) animator.Nodes.push_back(e.GetUUID());
			return c;
		};
		Entity left = limb("LeftFoot", 0.2f, 0.0f, hips, { 0, -0.45f, 0.02f }, { 0, -0.45f, -0.02f });
		Entity right = limb("RightFoot", -0.2f, 0.0f, hips, { 0, -0.45f, 0.02f }, { 0, -0.45f, -0.02f });
		Entity hand = limb("Hand", 0.2f, 0.5f, hips, { 0.3f, 0, 0 }, { 0.3f, 0, 0 });
		Entity head = scene.CreateEntity("Head", hips);
		head.GetTransform().Position = { 0.0f, 0.7f, 0.0f };
		animator.Nodes.push_back(head.GetUUID());
		// The left foot over a step 0.2 m high, the right one over a hole 0.1 m deep.
		auto block = [&](float x, float top)
		{
			Entity e = scene.CreateEntity("Block");
			e.GetTransform().Position = { x, top - 0.5f, 0.0f };
			e.AddComponent<BoxColliderComponent>();
			e.GetTransform().Scale = { 0.35f, 1.0f, 1.0f };
		};
		block(0.2f, 0.2f);
		block(-0.2f, -0.1f);
		Entity ball = scene.CreateEntity("Ball");
		ball.GetTransform().Position = { 0.5f, 1.2f, 0.4f };
		animator.IK = { { .Bone = "LeftFoot" }, { .Bone = "RightFoot" }, { .Bone = "Hand", .Does = AnimatorIK::Kind::Reach, .Target = ball.GetUUID() },
			{ .Bone = "Head", .Does = AnimatorIK::Kind::Look, .Target = ball.GetUUID() } };
		root.AddComponent<AnimatorComponent>(animator);
		ModelAnimator::Begin(scene);
		auto frames = [&](int n) { for (int i = 0; i < n; ++i) { ModelAnimator::Update(scene, 1.0f / 60.0f); ModelAnimator::ApplyIK(scene, 1.0f / 60.0f); } };
		frames(120);
		CHECK(scene.GetWorldPosition(left).y == doctest::Approx(0.1f + 0.2f).epsilon(0.02));   // as high over the step as over flat ground
		CHECK(scene.GetWorldPosition(right).y == doctest::Approx(0.1f - 0.1f).scale(1.0).epsilon(0.01));
		CHECK(scene.GetWorldPosition(hips).y == doctest::Approx(0.9f).epsilon(0.01));          // the body came down for the low foot
		CHECK(Near(scene.GetWorldPosition(hand), glm::vec3(0.5f, 1.2f, 0.4f), 0.01f));
		CHECK(glm::length(scene.GetWorldPosition(hand) - scene.GetWorldPosition(hand.GetParent())) == doctest::Approx(0.3f).epsilon(0.001));
		auto looks = [&] { return glm::normalize(glm::vec3(scene.GetWorldMatrix(head)[2])); };
		CHECK(glm::dot(looks(), glm::normalize(scene.GetWorldPosition(ball) - scene.GetWorldPosition(head))) > 0.999f);
		const glm::vec3 leftBefore = scene.GetWorldPosition(left);
		frames(600);
		CHECK(Near(scene.GetWorldPosition(left), leftBefore, 0.001f));                          // the same after ten more seconds

		// No further than a neck goes; without a target, back to the pose.
		ball.GetTransform().Position = { 3.0f, 1.6f, -0.2f };
		frames(300);
		CHECK(glm::degrees(std::acos(looks().z)) == doctest::Approx(70.0f).epsilon(0.02));
		auto& live = root.GetComponent<AnimatorComponent>();
		for (AnimatorIK& ik : live.IK) ik.Target = 0;
		frames(60);
		CHECK(looks().z > 0.999f);
		CHECK(scene.GetWorldPosition(hand).x == doctest::Approx(0.8f).epsilon(0.001));

		// Saved and read back; a copy's own target follows it.
		live.IK[3].Target = ball.GetUUID();
		live.IK[3].Limit = 50.0f;
		live.Events = { { "Walk", 0.25f, "step" } };
		live.RootMotion = true;
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Save(scene, {}), {}));
		const auto& copy = loaded.FindEntityByUUID(root.GetUUID()).GetComponent<AnimatorComponent>();
		REQUIRE(copy.IK.size() == 4);
		CHECK(copy.IK[2].Does == AnimatorIK::Kind::Reach);
		CHECK(copy.IK[3].Target == ball.GetUUID());
		CHECK(copy.IK[3].Limit == doctest::Approx(50.0f));
		REQUIRE(copy.Events.size() == 1);
		CHECK(copy.Events[0].Name == "step");
		CHECK(copy.RootMotion);
	}
}

TEST_SUITE("Stress")
{
	TEST_CASE("Stress: 200 characters of 20 bones, each a blend of three clips and a layer")
	{
		std::vector<ModelAnimation> clips;
		for (const char* name : { "Idle", "Walk", "Run", "Wave" })
		{
			std::vector<ModelAnimationChannel> channels;
			for (int node = 0; node < 20; ++node) channels.push_back(Turn(node, { 0, 0.25f, 0.5f, 0.75f, 1 }, { 0, 20, 0, -20, 0 }));
			clips.push_back(Clip(name, 1.0f, channels));
		}
		const auto shared = std::make_shared<std::vector<ModelAnimation>>(clips);
		Scene scene;
		for (int i = 0; i < 200; ++i)
		{
			Entity root = scene.CreateEntity("Character");
			AnimatorComponent animator;
			Entity parent = root;
			for (int b = 0; b < 20; ++b)
			{
				Entity bone = scene.CreateEntity("Bone " + std::to_string(b), b % 5 == 0 ? root : parent);
				animator.Nodes.push_back(bone.GetUUID());
				parent = bone;
			}
			animator.Clips = shared;
			AnimatorBlendTree tree;
			tree.Name = "Move";
			tree.Clips = { { "Idle", 0.0f }, { "Walk", 1.0f }, { "Run", 2.0f } };
			animator.BlendTrees.push_back(tree);
			animator.Clip = "Move";
			animator.SetFloat("Speed", static_cast<float>(i % 20) * 0.1f);
			AnimatorLayer wave;
			wave.Name = "Arm";
			wave.Motion = "Wave";
			wave.Mask = "Bone 10";
			wave.PlayOnStart = true;
			animator.Layers.push_back(wave);
			root.AddComponent<AnimatorComponent>(animator);
		}
		ModelAnimator::Begin(scene);
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < 100; ++i) ModelAnimator::Update(scene, 1.0f / 60.0f);
		MESSAGE("200 characters: ", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 100.0, " ms a frame");
	}
}
