#ifndef SCENE_COMPONENTS_H__INCLUDED
#define SCENE_COMPONENTS_H__INCLUDED

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <Core/UUID/UUID.h>
#include <Render/Material/Material.h>
#include <Render/Mesh/Mesh.h>
#include <Render/Model/ModelData.h>

namespace TNgine
{
	// Every entity has these three (added by Scene::CreateEntity).

	struct IDComponent
	{
		Core::UUID ID;   // stable across save/load (serialization, editor references)
	};

	struct TagComponent
	{
		std::string Name;
		// Off: the entity and its children are not drawn, picked or scripted (Unity's SetActive).
		bool Active = true;
	};

	struct TransformComponent
	{
		// Stable addresses (EnTT): scripts and tools may keep a reference to a transform
		// while other entities are created or destroyed.
		static constexpr auto in_place_delete = true;

		glm::vec3 Position = { 0.0f, 0.0f, 0.0f };
		glm::vec3 Rotation = { 0.0f, 0.0f, 0.0f };   // Euler angles in radians (X, Y, Z)
		glm::vec3 Scale = { 1.0f, 1.0f, 1.0f };

		glm::quat GetRotationQuat() const { return glm::quat(Rotation); }

		// Local matrix (relative to the parent): T * R * S.
		glm::mat4 GetLocalMatrix() const
		{
			return glm::translate(glm::mat4(1.0f), Position) * glm::toMat4(GetRotationQuat()) * glm::scale(glm::mat4(1.0f), Scale);
		}

		// Local axes (right-handed, -Z forward).
		glm::vec3 Forward() const { return GetRotationQuat() * glm::vec3(0.0f, 0.0f, -1.0f); }
		glm::vec3 Right() const { return GetRotationQuat() * glm::vec3(1.0f, 0.0f, 0.0f); }
		glm::vec3 Up() const { return GetRotationQuat() * glm::vec3(0.0f, 1.0f, 0.0f); }

		// Scene::GetWorldMatrix's memory (not saved): the matrices are reused while the values above
		// and the parent's world stay the same, so nothing has to say a transform changed.
		struct WorldCache
		{
			glm::vec3 Position = glm::vec3(0.0f), Rotation = glm::vec3(0.0f), Scale = glm::vec3(0.0f);   // what Local was made from
			glm::mat4 Local = glm::mat4(1.0f);
			glm::mat4 World = glm::mat4(1.0f);
			entt::entity Parent = entt::null;   // what World was made with
			uint64 ParentStamp = 0;
			uint64 Stamp = 0;                   // changes whenever World does (0: never computed)
		};
		mutable WorldCache Cache;
	};

	// Parent / children links. Children inherit their parent's world transform.
	struct RelationshipComponent
	{
		entt::entity Parent = entt::null;
		std::vector<entt::entity> Children;   // in hierarchy order
		uint64 Order = 0;                     // place among the scene's roots (Scene::GetRootEntities)
	};

	// Optional components.

	struct CameraComponent
	{
		float FovY = glm::radians(60.0f);
		float Near = 0.1f;
		float Far = 500.0f;
		bool Primary = true;   // the scene renders from the first primary camera
	};

	// A mesh and its PBR material (MaterialParams: Color, Texture, Metallic, Roughness, maps...).
	struct MeshRendererComponent : MaterialParams
	{
		Ref<Mesh> MeshAsset;
		// A shared material file ("Materials://Wood.tmat", Scene/MaterialAsset.h): the editor keeps
		// the parameters above equal to it. Empty: this renderer's own material.
		std::string Material;
	};

	// A landscape: a square grid of heights centred on the entity (its position and rotation; not
	// its scale), drawn by the entity's Mesh Renderer (the material) and solid for physics,
	// raycasts, characters and navigation (Scene/Terrain.h: sculpting, sampling).
	struct TerrainComponent
	{
		float Size = 64.0f;                 // metres, side of the square
		uint32 Resolution = 129;            // vertices per side (Size / (Resolution - 1) metres apart)
		float Height = 12.0f;               // metres at height 1
		float TextureTiling = 4.0f;         // metres per repeat of the material's textures
		bool Collides = true;
		std::vector<float> Heights;         // Resolution x Resolution, 0..1, row by row along +Z (empty: flat)

		// Painted ground: up to 4 layers over the Mesh Renderer's material (the base).
		struct Layer
		{
			std::string Name = "Layer";
			glm::vec3 Color = { 0.5f, 0.5f, 0.5f };   // sRGB, times the texture
			float Roughness = 0.9f;
			float Tiling = 4.0f;                      // metres per repeat of the texture
			Ref<RHITexture> Texture;                  // optional
		};
		static constexpr size_t MaxLayers = 4;
		std::vector<Layer> Layers;
		std::vector<glm::vec4> Paint;       // per vertex, how much of each layer (sum <= 1, the rest is the base); empty: none
		uint64 Version = 1;                 // bump after changing the values above: mesh and colliders follow

		// Runtime (not saved).
		uint64 BuiltVersion = 0;            // the version the mesh was built from
		int DirtyRow0 = -1, DirtyRow1 = -1; // rows of vertices sculpted since then (-1: none): only they are rebuilt
		Ref<RHITexture> PaintMap;           // Paint for the shader
		uint64 PaintVersion = 0;            // changes with Paint (foliage follows)
		int PaintRow0 = 0, PaintRow1 = 1 << 30;   // rows of Paint to send (none: PaintRow0 > PaintRow1)
		glm::vec4 BuiltShape = glm::vec4(0.0f);   // Size, Resolution, Height, TextureTiling the mesh was built with
	};

	// Water: a wavy rectangle around the entity (Scene/Water.h), see-through near the shore, where
	// rigid bodies float.
	struct WaterComponent
	{
		glm::vec2 Size = { 40.0f, 40.0f };              // metres along X and Z
		glm::vec3 ShallowColor = { 0.20f, 0.56f, 0.56f };   // sRGB
		glm::vec3 DeepColor = { 0.03f, 0.17f, 0.26f };
		float Clarity = 2.2f;         // metres of water through which a third of the bottom still shows
		float Foam = 0.45f;           // along the shore, up to this depth (0: none)
		float WaveHeight = 0.10f;     // metres
		float WaveLength = 7.0f;      // metres, of the longest
		float WaveSpeed = 1.0f;
		float Ripples = 0.35f;        // small ones, only seen
		float Buoyancy = 1.7f;        // push on a body wholly under, in times its weight (below 1: everything sinks)
		float Drag = 1.6f;            // how much it slows what moves in it
	};

	// Plants, rocks... spread over the entity's Terrain (Scene/Foliage.h): each type is a mesh stood
	// on the ground thousands of times, drawn in tiles skipped when out of view or past their
	// distance, at no CPU cost per plant. Types with a CollisionRadius are solid (tree trunks).
	struct FoliageColliders;   // Scene/Foliage.h
	struct FoliageComponent
	{
		static constexpr int AnyGround = -2, BaseGround = -1;   // Type::Ground, else the painted layer 0..3
		struct Type
		{
			std::string Name = "Grass";
			Ref<Mesh> MeshAsset;
			glm::vec3 Color = { 0.40f, 0.58f, 0.26f };   // sRGB, times the texture
			float Roughness = 0.85f;
			Ref<RHITexture> Texture;        // optional; its alpha cuts the shape out (leaf cards)
			float AlphaCutoff = 0.4f;
			float Density = 150.0f;         // per 100 square metres
			float MinScale = 0.7f, MaxScale = 1.3f;
			float MaxSlope = 35.0f;         // degrees: none on steeper ground
			int Ground = BaseGround;        // where it grows
			float Sway = 0.12f;             // metres the top moves in the wind (0: rigid)
			float ViewDistance = 45.0f;     // metres; they shrink away near it
			bool AlignToGround = false;     // stands along the ground's normal, not upright
			bool CastShadows = false;       // sun only
			uint32 Seed = 1;                // another seed: other spots
			// Solid: an upright capsule from the foot, in metres at scale 1 (radius 0: walked through).
			float CollisionRadius = 0.0f;
			float CollisionHeight = 1.0f;

			// Runtime (the renderer's).
			struct Tile { uint32 First, Count; glm::vec3 Center; float Radius; };
			Ref<RHIBuffer> Instances;
			std::vector<Tile> Tiles;
			uint32 InstanceCount = 0;
			uint64 BuiltKey = 0, PendingKey = 0;
			double PendingSince = 0.0;
		};
		std::vector<Type> Types;

		// Runtime: the solid ones, for physics (Foliage::GetColliders).
		std::shared_ptr<const FoliageColliders> Colliders;
		uint64 CollidersKey = 0;
	};

	// What is around it, baked (Bake in the inspector) and reflected by the surfaces in its box instead
	// of the sky (Scene/ReflectionProbes.h): rooms, caves, streets. The box is the entity's position
	// and Size, upright (its rotation is not used); it also corrects the reflections for where each
	// surface stands in it.
	struct ReflectionProbeComponent
	{
		glm::vec3 Size = glm::vec3(10.0f, 5.0f, 10.0f);   // metres (times the entity's scale)
		float BlendDistance = 1.0f;      // metres inside the box where it fades to what is outside it
		float Intensity = 1.0f;
		uint32 Resolution = 128;         // pixels of each of the six captures
		std::string Baked;               // its panorama (.hdr); empty: not baked yet

		// Runtime (not saved): bumped on each bake, so the renderer loads it again.
		uint32 Version = 0;
	};

	// Shines along the entity's forward axis (-Z rotated by its transform).
	struct DirectionalLightComponent
	{
		glm::vec3 Color = { 1.0f, 0.97f, 0.92f };
		float Intensity = 1.0f;
		float Ambient = 0.18f;
		bool CastShadows = true;        // cascaded shadow maps (first directional light only)
		float ShadowDistance = 40.0f;   // shadows fade out this far from the camera
	};

	// Shines in every direction from the entity's position, fading out to nothing at Range.
	struct PointLightComponent
	{
		glm::vec3 Color = { 1.0f, 0.85f, 0.6f };
		float Intensity = 4.0f;          // brightness about 1 m away
		float Range = 8.0f;              // metres; no light beyond (keeps the cost bounded)
		bool CastShadows = false;        // six shadow maps (a cube): the costliest light, keep few
	};

	// A cone along the entity's forward axis (-Z rotated by its transform).
	struct SpotLightComponent
	{
		glm::vec3 Color = { 1.0f, 1.0f, 1.0f };
		float Intensity = 8.0f;
		float Range = 12.0f;
		float InnerAngle = glm::radians(20.0f);   // full brightness inside (half angle)
		float OuterAngle = glm::radians(30.0f);   // dark outside (half angle)
		bool CastShadows = false;        // one shadow map along the cone
	};

	// A sound played by the entity (Audio/AudioEngine.h): at its place in 3D (Spatial) or flat
	// (music, ambience). The editor plays it in play mode; scripts can play sounds too.
	struct AudioSourceComponent
	{
		std::string Clip;                // "Audio://bounce.wav", or .ogg (long ones are decoded while they play)
		float Volume = 1.0f;
		float Pitch = 1.0f;
		bool Loop = false;
		bool PlayOnStart = true;         // when the game starts (or the entity appears while playing)
		bool Spatial = true;
		float MinDistance = 1.0f;        // full volume closer than this
		float MaxDistance = 30.0f;       // silent beyond this
		float LowPass = 22000.0f;        // Hz: highs above it are cut (muffled); 20000 and up: off
		float Reverb = 0.0f;             // how much goes to the scene's room echo, 0..1
		float HighPass = 10.0f;          // Hz: lows below it are cut (a radio, a telephone); 20 and down: off
		float Echo = 0.0f;               // how much goes to the scene's echo (repeats), 0..1
	};

	// A motion made of several clips, mixed by parameters the game sets (AnimatorComponent::SetFloat):
	// idle, walk and run along a Speed; or the four walks in the plane of two. The clips keep step
	// with each other (same point of their cycle), whatever their lengths.
	struct AnimatorBlendTree
	{
		struct Entry
		{
			std::string Clip;
			float X = 0.0f;              // where this clip is the only one, along ParameterX
			float Y = 0.0f;              // and along ParameterY
		};
		std::string Name;                // played by this name, like a clip
		std::string ParameterX = "Speed";
		std::string ParameterY;          // empty: one parameter
		std::vector<Entry> Clips;
	};

	// What a character can be doing (standing, jumping, climbing...): a motion, until a transition
	// leads to another state.
	struct AnimatorState
	{
		std::string Name;
		std::string Motion;              // a clip or a blend tree
		float Speed = 1.0f;
		bool Loop = true;
		glm::vec2 Position = glm::vec2(0.0f);   // in the editor's graph
	};

	// What must be true for a transition, about one of the animator's parameters.
	struct AnimatorCondition
	{
		enum class Test : uint8
		{
			Greater, Less,
			On, Off,                     // a SetBool (or any number: 0 is off)
			Trigger                      // SetTrigger: once, used up by the transition
		};
		std::string Parameter;
		Test Is = Test::On;
		float Value = 0.0f;              // Greater, Less
	};

	struct AnimatorTransition
	{
		std::string From;                // a state (empty: from any, but the target itself)
		std::string To;
		std::vector<AnimatorCondition> Conditions;   // all of them
		float Duration = 0.2f;           // seconds of cross-fade
		float ExitTime = -1.0f;          // only from this part of the motion (0.9: near its end); below 0: any time
	};

	// A node's pose gathered from several clips: each property is the average of what was added to
	// it, by weight (nothing added: no clip animates it).
	struct AnimatorNodePose
	{
		glm::vec3 Position = glm::vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		glm::vec3 Scale = glm::vec3(1.0f);
		std::vector<float> Morph;
		float PositionWeight = 0.0f, RotationWeight = 0.0f, ScaleWeight = 0.0f, MorphWeight = 0.0f;
	};

	// A motion over the animator's main one: the whole body or from one bone on (wave while walking).
	struct AnimatorLayer
	{
		std::string Name;
		std::string Motion;              // a clip or a blend tree
		std::string Mask;                // a bone: it and what hangs from it (empty: everything)
		float Weight = 1.0f;             // 0..1: its share against what is under it
		bool Additive = false;           // added to it (breathing, leaning, recoil) instead of in its place
		bool Loop = true;
		bool PlayOnStart = false;
		float Speed = 1.0f;

		// Runtime (not saved).
		bool Playing = false;
		float Time = 0.0f, Length = 0.0f;
		float Fade = 0.0f;               // seconds to come in or leave
		float Level = 0.0f;              // 0..1: how far in it is
		bool Applied = false;
		std::vector<uint8> NodeMask;
		std::string NodeMaskFor;
	};

	// Something that happens at a point of a clip (a footstep, the hit of a sword): told to the
	// scripts of the animator's entity and of its parents (Script::OnAnimationEvent).
	struct AnimatorEvent
	{
		std::string Clip;
		float Time = 0.0f;               // 0 the clip's start .. 1 its end
		std::string Name;
	};

	// A bone adjusted to the world after the animation (inverse kinematics, Scene/ModelIK.cpp).
	struct AnimatorIK
	{
		enum class Kind : uint8
		{
			Ground,                      // a foot: on the ground under it (slopes, stairs); the hips follow
			Reach,                       // a hand: on an entity, the two bones above it bend
			Look                         // a head: turned to an entity
		};
		std::string Bone;
		Kind Does = Kind::Ground;
		uint64 Target = 0;               // Reach, Look: the entity
		float Weight = 1.0f;             // 0 as animated .. 1 all the way
		float Distance = 0.45f;          // Ground: how far above or below the feet the ground is looked for (metres)
		float Limit = 70.0f;             // Look: degrees from straight ahead

		// Runtime (not saved).
		uint64 BoneEntity = 0;
		std::string BoneFor;
		float Offset = 0.0f, Level = 0.0f;
		glm::vec3 Normal = glm::vec3(0.0f, 1.0f, 0.0f), Point = glm::vec3(0.0f), Looks = glm::vec3(0.0f);
		bool Turned = false;
	};

	// On the root of an imported model with animations or a skin (Scene/ModelAnimator.h): plays
	// the model's clips (walk, run, open...) on its node entities, like Unity's Animator.
	struct AnimatorComponent
	{
		std::string ModelPath;           // "Models://Fox/Fox.gltf": where the clips come from
		std::string Clip;                // the clip or blend tree to play (empty: the first clip)
		bool PlayOnStart = true;
		bool Loop = true;
		float Speed = 1.0f;
		std::vector<uint64> Nodes;       // the model's nodes (in ModelData::Nodes order) -> entity UUIDs

		float CrossFadeTime = 0.25f;     // seconds a change of clip blends over (inspector, CrossFade's default)
		std::vector<AnimatorBlendTree> BlendTrees;
		std::vector<AnimatorLayer> Layers;             // each over the ones before
		std::map<std::string, float> Parameters;       // what the blend trees and the transitions follow

		std::vector<AnimatorEvent> Events;
		std::vector<AnimatorIK> IK;
		// The clips' own walk moves the entity: what they move their root bone by, along the ground, is
		// taken from the bone and given to the entity (its Character Controller, if it has one).
		bool RootMotion = false;
		bool RootMotionTurns = false;    // and its turns around the up axis (off: they stay on the bone)

		// A state machine: with states, the animator plays theirs (Clip and Loop are not used) and goes
		// from one to the next by itself.
		std::vector<AnimatorState> States;
		std::vector<AnimatorTransition> Transitions;   // the first whose conditions hold is taken (those from any state first)
		std::string EntryState;                        // where it starts (empty: the first)
		glm::vec2 AnyStatePosition = glm::vec2(0.0f, -110.0f);   // in the editor's graph

		// Runtime (not saved).
		std::shared_ptr<const std::vector<ModelAnimation>> Clips;
		float Time = 0.0f;
		float Length = 0.0f;             // of what plays, when Time was last moved
		float FadeFromLength = 0.0f;
		struct RestNode { glm::vec3 Position = glm::vec3(0.0f); glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f); glm::vec3 Scale = glm::vec3(1.0f); std::vector<float> Morph; };
		std::vector<RestNode> Rest;      // the nodes before any animation

		std::vector<std::string> Fired;  // the events of the last update, by name
		glm::vec3 RootDelta = glm::vec3(0.0f);   // what root motion moved it by in the last update (world)
		float RootTurn = 0.0f;           // and turned it by (radians)
		int RootNode = -2;               // the bone it is read from (-1: none, -2: not looked for yet)
		struct KeptBone { uint64 Bone; glm::vec3 Position; glm::vec3 Rotation; };
		std::vector<KeptBone> BeforeIK;  // the bones the IK moved, as the animation had left them

		// A bone's IK, to change its Target or Weight (null: it has none).
		AnimatorIK* FindIK(const std::string& bone)
		{
			for (AnimatorIK& ik : IK) if (ik.Bone == bone) return &ik;
			return nullptr;
		}

		// The blend trees' parameters (walking speed, direction...).
		void SetFloat(const std::string& name, float value) { Parameters[name] = value; }
		void SetBool(const std::string& name, bool value) { Parameters[name] = value ? 1.0f : 0.0f; }
		void SetTrigger(const std::string& name) { Parameters[name] = 1.0f; }       // stays until a transition uses it
		void ResetTrigger(const std::string& name) { Parameters[name] = 0.0f; }
		bool GetBool(const std::string& name) const { return GetFloat(name) != 0.0f; }

		// The state machine: where it is now, and going somewhere without waiting for a transition.
		std::string State;               // empty: not running
		bool IsIn(const std::string& state) const { return State == state; }
		void GoTo(const std::string& state, float fade = -1.0f)
		{
			WantedState = state;
			WantedFade = fade < 0.0f ? CrossFadeTime : fade;
			Manual = false;
			Playing = true;
		}
		std::string WantedState;
		float WantedFade = 0.0f;
		bool Manual = false;             // Play or CrossFade took over from the states (until GoTo, or Play())
		float Progress = 0.0f, PreviousProgress = 0.0f;   // how many times through its motion since it entered
		float StateSpeed = 1.0f;
		bool StateLoop = true;
		bool Loops() const { return State.empty() ? Loop : StateLoop; }
		float GetFloat(const std::string& name) const { auto it = Parameters.find(name); return it != Parameters.end() ? it->second : 0.0f; }

		// Starts a layer over the main motion (motion: another one than it has), or ends it, over
		// `fade` seconds. A layer that does not loop ends by itself. False: no such layer.
		bool PlayLayer(const std::string& name, const std::string& motion = {}, float fade = -1.0f)
		{
			for (AnimatorLayer& layer : Layers)
			{
				if (layer.Name != name) continue;
				if (!motion.empty()) layer.Motion = motion;
				layer.Time = layer.Length = 0.0f;
				layer.Fade = fade < 0.0f ? CrossFadeTime : fade;
				layer.Playing = true;
				return true;
			}
			return false;
		}
		bool StopLayer(const std::string& name, float fade = -1.0f)
		{
			for (AnimatorLayer& layer : Layers)
			{
				if (layer.Name != name) continue;
				layer.Fade = fade < 0.0f ? CrossFadeTime : fade;
				layer.Playing = false;
				return true;
			}
			return false;
		}
		AnimatorLayer* FindLayer(const std::string& name)
		{
			for (AnimatorLayer& layer : Layers) if (layer.Name == name) return &layer;
			return nullptr;
		}

		bool Playing = false;
		std::string FadeFrom;            // the clip being faded out (empty: none)
		float FadeFromTime = 0.0f;
		float Fade = 0.0f;               // 0..1: how far the new clip has taken over
		float FadeDuration = 0.0f;
		float FadeFromSpeed = 1.0f;
		bool FadeFromLoop = true;
		std::vector<AnimatorNodePose> FadePose;   // a fade cut short by another: from the pose it had reached
		std::vector<AnimatorNodePose> BasePose;   // the last pose of a fade, before the layers

		// What plays now becomes what is faded out.
		void BeginFade(float seconds)
		{
			if (!FadeFrom.empty() || !FadePose.empty())
			{
				FadePose = BasePose;
				FadeFrom.clear();
			}
			else
			{
				FadeFrom = Clip;
				FadeFromTime = Time;
				FadeFromLength = Length;
				FadeFromSpeed = StateSpeed;
				FadeFromLoop = Loops();
			}
			Fade = 0.0f;
			FadeDuration = seconds;
		}
		void EndFade() { FadeFrom.clear(); FadePose.clear(); }

		// Starts a clip at once (the current pose is dropped). Without a name: what it was set to
		// play, its states from the entry if it has some.
		void Play(const std::string& clip = {})
		{
			if (!clip.empty()) Clip = clip;
			Manual = !clip.empty();
			State.clear();
			StateSpeed = 1.0f;
			Time = Length = 0.0f;
			Playing = true;
			EndFade();
		}
		// Starts a clip blended in over `seconds` from what plays now (walk -> run without a jump).
		void CrossFade(const std::string& clip, float seconds = -1.0f)
		{
			if (seconds < 0.0f) seconds = CrossFadeTime;
			if (!Clip.empty() && clip != Clip && seconds > 0.0f) BeginFade(seconds);   // from the current pose, playing or ended
			else EndFade();
			Clip = clip;
			Manual = true;
			State.clear();
			StateSpeed = 1.0f;
			Time = Length = 0.0f;
			Playing = true;
		}
		void Stop() { Playing = false; State.clear(); WantedState.clear(); EndFade(); }
	};

	// The shapes of a mesh with morph targets (a face: smile, blink...): how much of each, usually
	// 0..1. Animators move them; scripts may too. On the entity of the mesh.
	struct MorphTargetsComponent
	{
		std::vector<float> Weights;              // one per target (their names: Mesh::GetMorphNames)
	};

	// A mesh deformed by a skeleton (glTF skin): each vertex follows up to 8 joints, which are
	// entities of the model (bones). The renderer skins it on the GPU every frame.
	struct SkinnedMeshComponent
	{
		std::vector<uint64> Joints;              // entity UUIDs
		std::vector<glm::mat4> InverseBind;      // one per joint (mesh space -> joint space, in the bind pose)
	};

	// Keyframe animation of the entity's transform (Scene/Animation.h).
	struct AnimationComponent
	{
		struct Key
		{
			float Time = 0.0f;                       // seconds
			glm::vec3 Position = glm::vec3(0.0f);    // local, like TransformComponent
			glm::vec3 Rotation = glm::vec3(0.0f);    // Euler angles in radians
			glm::vec3 Scale = glm::vec3(1.0f);
		};
		enum class PlayMode : uint8 { Once, Loop, PingPong };

		std::vector<Key> Keys;           // sorted by time
		PlayMode Mode = PlayMode::Loop;
		float Speed = 1.0f;
		bool Smooth = true;              // ease in and out between keys (off: constant speed)
		bool PlayOnStart = true;

		bool Playing = false;            // runtime (not saved)
		float Time = 0.0f;               // runtime (not saved)
		void Play(float from = 0.0f) { Playing = true; Time = from; }
		void Stop() { Playing = false; }
	};

	// A particle system (Scene/Particles.h): particles leave the entity along its up axis (Y) in a
	// cone, live a while, change size and colour, fall or rise, and fade out.
	struct ParticleEmitterComponent
	{
		bool Playing = true;             // emitting (from the start)
		bool Loop = true;
		float Duration = 5.0f;           // one cycle: emission stops after it unless looping (bursts repeat)
		float Rate = 20.0f;              // particles per second
		int Burst = 0;                   // particles at the start of each cycle
		int MaxParticles = 500;
		float LifetimeMin = 1.0f, LifetimeMax = 2.0f;
		float SpeedMin = 1.0f, SpeedMax = 2.0f;
		float ConeAngle = 25.0f;         // degrees around +Y; 180: every direction
		float SpawnRadius = 0.0f;        // start anywhere in this sphere
		float SizeStart = 0.2f, SizeEnd = 0.05f;
		float SizeRandom = 0.2f;         // +- share of the size per particle
		float Spin = 0.0f;               // rad/s, random either way
		glm::vec4 ColorStart = { 1.0f, 0.8f, 0.35f, 1.0f };   // sRGB + alpha
		glm::vec4 ColorEnd = { 1.0f, 0.25f, 0.05f, 0.0f };
		float Intensity = 2.0f;          // brightness (> 1 glows through the bloom)
		float Gravity = 0.0f;            // share of the world's gravity (negative: rises)
		float Drag = 0.0f;
		bool Additive = true;            // light (fire, sparks) or alpha blended (smoke)
		bool WorldSpace = true;          // off: particles move with the entity

		int EmitRequest = 0;             // particles to emit at the next update (not saved)
		void Emit(int count) { EmitRequest += count; }
	};

	// ---- Physics (Scene/Physics.h) ----

	enum class BodyType : uint8
	{
		Static,      // never moves (an entity with a collider and no rigidbody is static too)
		Dynamic,     // moved by gravity, forces and collisions
		Kinematic    // moved by its Velocity only (scripts), pushes dynamic bodies, is never pushed
	};

	// A body moved by the physics: it slides, falls, tips over and spins (FreezeRotation: never turns,
	// for characters).
	struct RigidbodyComponent
	{
		BodyType Type = BodyType::Dynamic;
		float Mass = 1.0f;
		float GravityScale = 1.0f;
		float Restitution = 0.0f;     // bounciness, 0..1 (0 like Unity: stacks settle; balls set more)
		float Friction = 0.5f;
		float LinearDamping = 0.05f;  // air drag
		float AngularDamping = 0.05f;
		bool FreezeRotation = false;
		bool Continuous = false;      // swept along each step from half its thickness on (every body is from its full thickness on)
		float Buoyancy = 1.0f;        // in Water: times the water's push (0: sinks like a stone)
		glm::vec3 Velocity = glm::vec3(0.0f);          // m/s, world space
		glm::vec3 AngularVelocity = glm::vec3(0.0f);   // rad/s around world axes
		glm::vec3 Force = glm::vec3(0.0f);      // accumulated until the next physics step, then cleared
	};

	// Ties this entity's rigidbody to another body, or to a point of the world:
	//   Ball    the two anchors stay together (pendulums, chains, hanging lamps)
	//   Rope    the anchors can come closer but never further apart than Length
	//   Spring  pulled back towards Length (Stiffness, Damping)
	struct JointComponent
	{
		enum class Kind : uint8 { Ball, Rope, Spring, Hinge, Slider };
		Kind Type = Kind::Ball;
		uint64 Connected = 0;                        // the other entity's UUID; 0: a fixed point of the world
		glm::vec3 Anchor = glm::vec3(0.0f);          // on this entity (its local space)
		glm::vec3 ConnectedAnchor = glm::vec3(0.0f); // on the other entity (local), or the world point
		float Length = 1.0f;                         // rope: the longest; spring: at rest
		float Stiffness = 60.0f;                     // spring, newtons per metre
		float Damping = 2.0f;                        // spring
		bool AutoConfigure = true;                   // at the start: the other anchor / length from where things are

		// Hinge: a ball that only turns around Axis (doors, wheels, levers). The angle is 0 where
		// things stood at the start, counted around the axis (degrees).
		// Slider: no turning at all, it only moves along Axis (lifts, drawers, pistons). The
		// position is 0 where it stood at the start (metres along the axis).
		glm::vec3 Axis = glm::vec3(0.0f, 1.0f, 0.0f);   // in this entity's space
		bool UseLimits = false;
		float LowerAngle = -90.0f;                   // hinge
		float UpperAngle = 90.0f;
		float LowerDistance = -1.0f;                 // slider
		float UpperDistance = 1.0f;
		bool UseMotor = false;
		float MotorSpeed = 90.0f;                    // hinge: degrees per second; slider: metres per second
		float MotorTorque = 50.0f;                   // the most it pushes (hinge: newton metres; slider: newtons)
		float Angle = 0.0f;                          // written by the physics: the hinge's angle now (scripts read it)
		float Position = 0.0f;                       // written by the physics: the slider's position now
	};

	// Collision shapes, in the entity's space (its scale and rotation apply).
	struct BoxColliderComponent
	{
		glm::vec3 Size = glm::vec3(1.0f);   // full size before the entity's scale (1 = a unit cube mesh)
		glm::vec3 Offset = glm::vec3(0.0f);
		bool IsTrigger = false;             // reports overlaps, does not collide
	};

	// The entity's mesh (MeshRenderer) as it is, triangle by triangle: levels, rocks, buildings. For
	// what does not fall: a Dynamic body with it uses the mesh's box instead.
	struct MeshColliderComponent
	{
		bool DoubleSided = false;           // also solid from behind (open meshes: sheets, walls without thickness)
		// Its convex hull instead of its triangles (always for dynamic bodies: a model that falls,
		// rolls and tumbles). Faster, and what moves needs it.
		bool Convex = false;
	};

	// A capsule standing along the entity's Y axis (characters): a cylinder with round ends.
	struct CapsuleColliderComponent
	{
		float Radius = 0.5f;                // before the entity's scale (largest of X and Z)
		float Height = 2.0f;                // end to end, round ends included (scaled by Y)
		glm::vec3 Offset = glm::vec3(0.0f);
		bool IsTrigger = false;
	};

	// A character moved by scripts (Physics::MoveCharacter, Script::Move), like Unity's Character
	// Controller: an upright capsule that slides along walls, walks up slopes up to SlopeLimit and
	// steps up to StepOffset, keeps to the ground going down, and pushes dynamic bodies. Other
	// bodies and raycasts see its capsule. Gravity and jumps are the script's (Grounded tells).
	struct CharacterControllerComponent
	{
		float Radius = 0.4f;
		float Height = 1.8f;                 // end to end
		glm::vec3 Offset = glm::vec3(0.0f, 0.9f, 0.0f);   // the capsule's centre from the entity (its feet at the origin)
		float SlopeLimit = 45.0f;            // degrees: steeper is a wall
		float StepOffset = 0.3f;             // metres: higher is a wall
		float PushStrength = 1.0f;           // how hard it pushes dynamic bodies (0: not at all)

		// Results of the last move (not saved).
		bool Grounded = false;
		bool HitSide = false;
		bool HitCeiling = false;
		glm::vec3 GroundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
	};

	// Spins at a rate per axis, like Unreal's Rotating Movement (Scene/Movement.h).
	struct RotatingMovementComponent
	{
		glm::vec3 RotationRate = glm::vec3(0.0f, 90.0f, 0.0f);   // degrees per second around X, Y, Z
		bool LocalSpace = true;              // around its own axes (off: the world's)
	};

	// Flies like Unreal's Projectile Movement: from its forward axis (-Z) at InitialSpeed when the
	// game starts, falling with gravity; what it hits (a ray along its path) it bounces off or
	// sticks in. After Lifetime seconds it is destroyed.
	struct ProjectileMovementComponent
	{
		float InitialSpeed = 15.0f;
		float MaxSpeed = 0.0f;               // 0: no limit
		float GravityScale = 1.0f;
		bool ShouldBounce = false;
		float Bounciness = 0.6f;             // share of the speed into a surface kept (bouncing)
		float Friction = 0.2f;               // share of the speed along a surface lost per bounce
		float StopSpeed = 0.5f;              // slower than this after a bounce: it stops
		float Radius = 0.1f;                 // how far from a surface it stops
		bool RotationFollowsVelocity = true;
		float Lifetime = 0.0f;               // seconds; 0: forever

		// Runtime (not saved).
		glm::vec3 Velocity = glm::vec3(0.0f);
		float Age = 0.0f;
		bool Stopped = false;
		int HitCount = 0;
		void Launch(const glm::vec3& velocity) { Velocity = velocity; Stopped = false; }
	};

	// A camera boom, like Unreal's Spring Arm: its children (a camera) are held TargetArmLength
	// behind it (along its +Z), looking along it; walls between pull them in (and the length
	// grows back smoothly with lag).
	struct SpringArmComponent
	{
		float TargetArmLength = 4.0f;
		glm::vec3 TargetOffset = glm::vec3(0.0f, 1.5f, 0.0f);   // world: where the arm starts above the entity
		glm::vec3 SocketOffset = glm::vec3(0.0f);              // the arm's space: the end moved (over the shoulder)
		bool DoCollisionTest = true;
		float ProbeSize = 0.2f;              // the end stays this far from walls
		bool EnableLag = true;
		float LagSpeed = 6.0f;

		// Runtime (not saved).
		float CurrentLength = 0.0f;
		bool Started = false;
	};

	// A fading ribbon behind a moving entity (sword swings, rockets, magic), like Unreal's ribbon
	// trails and Unity's Trail Renderer. Points are dropped as it moves and fade over Lifetime.
	struct TrailComponent
	{
		float Lifetime = 0.6f;               // seconds a point lasts
		float MinDistance = 0.08f;           // between two points
		float WidthStart = 0.3f;             // at the head
		float WidthEnd = 0.0f;               // at the tail
		glm::vec4 ColorStart = { 1.0f, 0.8f, 0.35f, 1.0f };   // sRGB + alpha
		glm::vec4 ColorEnd = { 1.0f, 0.3f, 0.1f, 0.0f };
		float Intensity = 2.0f;              // > 1 glows through the bloom
		bool Additive = true;                // light (fire, magic) or alpha blended (smoke, ink)
		bool Emitting = true;
		glm::vec3 Offset = glm::vec3(0.0f);  // where on the entity it comes from

		struct Point { glm::vec3 Position; float Age; };
		std::vector<Point> Points;           // runtime: oldest first
	};

	// A smooth curve through points (Scene/Spline.h), like Unreal's Spline component: rails,
	// patrol routes, camera paths. Points are in the entity's space.
	struct SplineComponent
	{
		std::vector<glm::vec3> Points = { { -2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -2.0f }, { 2.0f, 0.0f, 0.0f } };
		bool Closed = false;                 // back to the first point (a loop)
	};

	// Travels along a spline at a speed (wagons, platforms, patrols).
	struct SplineFollowerComponent
	{
		enum class Mode : uint8 { Loop, PingPong, Once };
		uint64 Spline = 0;                   // the entity with the SplineComponent
		float Speed = 2.0f;                  // metres per second
		Mode Repeat = Mode::Loop;
		bool OrientToPath = true;            // faces along the curve (forward is -Z)
		float StartDistance = 0.0f;          // metres along the curve at the start

		// Runtime (not saved).
		float Distance = 0.0f;
		float Direction = 1.0f;
		bool Started = false;
		bool Finished = false;
	};

	// Pushes rigidbodies out from (or in towards) the entity within a radius, like Unreal's Radial
	// Force: a blast (FireImpulse, on start, or every RepeatInterval seconds) and / or a steady force.
	struct RadialForceComponent
	{
		enum class Falloff : uint8 { Constant, Linear };
		float Radius = 5.0f;
		float ImpulseStrength = 10.0f;       // a blast: the speed given at the centre (negative: pulls in)
		bool VelocityChange = true;          // the same speed whatever the mass (off: heavier bodies move less)
		float ForceStrength = 0.0f;          // a steady push, newtons (negative: a pull, like a vortex)
		Falloff Decay = Falloff::Linear;     // weaker towards the radius
		bool FireOnStart = false;
		float RepeatInterval = 0.0f;         // seconds between blasts (0: none)
		float UpwardBias = 0.3f;             // the blast direction lifted (debris flies up)

		// Runtime (not saved).
		bool FireRequested = false;
		float Timer = 0.0f;
		int Fired = 0;
		void FireImpulse() { FireRequested = true; }
	};

	// Text in the world (signs, labels, scores, damage numbers), like Unreal's Text Render: drawn
	// with the interface's font (sharp at any size), unlit, in the entity's XY plane facing +Z,
	// or turned to the camera. Scripts change Text at any time.
	struct TextRenderComponent
	{
		enum class Alignment : uint8 { Left, Center, Right };
		std::string Text = "Text";           // '\n' starts a new line
		float Size = 0.5f;                   // height of a line, metres
		glm::vec4 Color = { 1.0f, 1.0f, 1.0f, 1.0f };   // sRGB + alpha
		float Intensity = 1.0f;              // > 1 glows through the bloom
		Alignment Align = Alignment::Center;
		bool FaceCamera = false;             // turned to the camera (upright), like a billboard
	};

	// Always faces the camera when drawn (sprites, signs, far trees), like Unreal's Billboard.
	// Only the drawing turns: the entity's own rotation (and its colliders) stay as they are.
	struct BillboardComponent
	{
		bool LockY = true;                   // turns around the vertical only (stays upright)
		glm::vec3 RotationOffset = glm::vec3(0.0f);   // degrees, after facing (a flat plane: X 90)
	};

	// Walks to a destination along the navigation grid (Scene/Navigation.h), like Unity's
	// NavMeshAgent: round obstacles, up ramps and stairs. Moves through the entity's Character
	// Controller when it has one (then bodies and walls stop it too), else along the surface.
	struct NavAgentComponent
	{
		float Speed = 3.5f;                  // metres per second
		float StoppingDistance = 0.6f;       // close enough to the destination
		float TurnSpeed = 10.0f;             // how fast it faces where it goes (0: never turns)
		uint64 Follow = 0;                   // an entity to go to, again and again (0: the destination)

		// Runtime (not saved).
		glm::vec3 Destination = glm::vec3(0.0f);
		bool HasDestination = false;
		bool Arrived = false;
		bool PathFailed = false;             // no way there
		std::vector<glm::vec3> Path;
		size_t Next = 0;
		glm::vec3 PlannedGoal = glm::vec3(0.0f);
		float RepathTimer = 0.0f;
		float Vertical = 0.0f;               // falling speed (with a Character Controller)
		bool Dirty = false;
		void SetDestination(const glm::vec3& point) { Destination = point; HasDestination = true; Follow = 0; Dirty = true; Arrived = false; }
		void SetFollow(uint64 entity) { Follow = entity; Dirty = true; Arrived = false; }
		void Stop() { HasDestination = false; Follow = 0; Path.clear(); }
	};

	struct SphereColliderComponent
	{
		float Radius = 0.5f;                // before the entity's scale (largest axis)
		glm::vec3 Offset = glm::vec3(0.0f);
		bool IsTrigger = false;
	};

	// On the root of a prefab's copy: which prefab it comes from ("Prefabs://Crate.tprefab").
	// Editors use it to apply changes back to the prefab, revert to it, or update the copies.
	struct PrefabInstanceComponent
	{
		std::string Path;
	};

	// C++ script attached to the entity, by class name (TNGINE_SCRIPT(ClassName)).
	// The name, not a pointer, is stored so the link survives a hot reload of the script module.
	// A value set in the editor for one of the script's fields (Script::OnFields).
	struct ScriptValue
	{
		enum class Kind : uint8 { Number, Bool, Vector, Entity, Text };
		Kind Type = Kind::Number;
		glm::vec4 Data = glm::vec4(0.0f);   // number: x, bool: x != 0, vector: xyz
		uint64 Id = 0;                      // entity: its UUID (0: none)
		std::string Text;                   // text: a name, an asset path ("Audio://jump.wav")
	};

	// The entity's scripts: the first one (ClassName, Values) and any number more (Extra), each
	// running its own instance, like several MonoBehaviours on one GameObject.
	struct ScriptComponent
	{
		using ValueMap = std::unordered_map<std::string, ScriptValue>;
		struct Slot
		{
			std::string ClassName;
			ValueMap Values;
		};

		std::string ClassName;   // e.g. "Rotator"
		ValueMap Values;         // by field name, given to new instances
		std::vector<Slot> Extra; // the second script and after

		ScriptComponent() = default;
		explicit ScriptComponent(std::string className) : ClassName(std::move(className)) {}

		size_t Count() const { return 1 + Extra.size(); }
		const std::string& ClassAt(size_t i) const { return i == 0 ? ClassName : Extra[i - 1].ClassName; }
		std::string& ClassAt(size_t i) { return i == 0 ? ClassName : Extra[i - 1].ClassName; }
		const ValueMap& ValuesAt(size_t i) const { return i == 0 ? Values : Extra[i - 1].Values; }
		ValueMap& ValuesAt(size_t i) { return i == 0 ? Values : Extra[i - 1].Values; }
		bool HasClass(const std::string& name) const
		{
			for (size_t i = 0; i < Count(); ++i) if (ClassAt(i) == name) return true;
			return false;
		}
		// Adds a script (the first slot when it is still empty).
		void Add(const std::string& className)
		{
			if (ClassName.empty() && Extra.empty()) ClassName = className;
			else Extra.push_back({ className, {} });
		}
		// Removes slot i (the next one moves up when the first goes).
		void RemoveAt(size_t i)
		{
			if (i == 0)
			{
				if (Extra.empty()) { ClassName.clear(); Values.clear(); return; }
				ClassName = std::move(Extra.front().ClassName);
				Values = std::move(Extra.front().Values);
				Extra.erase(Extra.begin());
			}
			else if (i - 1 < Extra.size())
			{
				Extra.erase(Extra.begin() + static_cast<std::ptrdiff_t>(i - 1));
			}
		}
	};
}

#endif // !SCENE_COMPONENTS_H__INCLUDED
