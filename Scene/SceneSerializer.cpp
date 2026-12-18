#include "SceneSerializer.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>
#include <unordered_map>

#include <Core/Utils/Utils.hpp>

using namespace TNgine;
using Json = SceneSerializer::Json;

namespace
{
	constexpr const char* kConditionNames[] = { "greater", "less", "on", "off", "trigger" };   // AnimatorCondition::Test
	constexpr const char* kIKNames[] = { "ground", "reach", "look" };   // AnimatorIK::Kind

	// Rounds away float noise so files stay readable and diff-friendly (0.3, not 0.30000001192).
	double Num(float value)
	{
		const double rounded = std::round(static_cast<double>(value) * 100000.0) / 100000.0;
		return rounded == 0.0 ? 0.0 : rounded;   // no "-0.0"
	}

	// Binary data in a JSON string (terrain heights).
	constexpr char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

	std::string EncodeBase64(const std::string& bytes)
	{
		std::string out;
		out.reserve((bytes.size() + 2) / 3 * 4);
		for (size_t i = 0; i < bytes.size(); i += 3)
		{
			const uint32 b0 = static_cast<uint8>(bytes[i]);
			const uint32 b1 = i + 1 < bytes.size() ? static_cast<uint8>(bytes[i + 1]) : 0u;
			const uint32 b2 = i + 2 < bytes.size() ? static_cast<uint8>(bytes[i + 2]) : 0u;
			const uint32 triple = (b0 << 16) | (b1 << 8) | b2;
			out += kBase64[(triple >> 18) & 63];
			out += kBase64[(triple >> 12) & 63];
			out += i + 1 < bytes.size() ? kBase64[(triple >> 6) & 63] : '=';
			out += i + 2 < bytes.size() ? kBase64[triple & 63] : '=';
		}
		return out;
	}

	std::string DecodeBase64(const std::string& text)
	{
		int value[256];
		std::fill(std::begin(value), std::end(value), -1);
		for (int i = 0; i < 64; ++i) value[static_cast<uint8>(kBase64[i])] = i;
		std::string out;
		out.reserve(text.size() / 4 * 3);
		uint32 buffer = 0;
		int bits = 0;
		for (char ch : text)
		{
			const int v = value[static_cast<uint8>(ch)];
			if (v < 0) continue;   // padding, line breaks
			buffer = (buffer << 6) | static_cast<uint32>(v);
			bits += 6;
			if (bits >= 8)
			{
				bits -= 8;
				out += static_cast<char>((buffer >> bits) & 0xFF);
			}
		}
		return out;
	}

	Json Vec(const glm::vec3& v) { return Json::array({ Num(v.x), Num(v.y), Num(v.z) }); }
	Json Vec(const glm::vec4& v) { return Json::array({ Num(v.x), Num(v.y), Num(v.z), Num(v.w) }); }

	glm::vec3 ReadVec3(const Json& j, const char* key, const glm::vec3& fallback)
	{
		if (!j.contains(key) || !j[key].is_array() || j[key].size() < 3) return fallback;
		const Json& a = j[key];
		return { a[0].get<float>(), a[1].get<float>(), a[2].get<float>() };
	}

	glm::vec4 ReadVec4(const Json& j, const char* key, const glm::vec4& fallback)
	{
		if (!j.contains(key) || !j[key].is_array() || j[key].size() < 3) return fallback;
		const Json& a = j[key];
		return { a[0].get<float>(), a[1].get<float>(), a[2].get<float>(), a.size() > 3 ? a[3].get<float>() : 1.0f };
	}

	uint64 ParseId(const Json& j)
	{
		if (j.is_string()) return std::stoull(j.get<std::string>());
		if (j.is_number_unsigned()) return j.get<uint64>();
		return 0;
	}

	// Like dump(2), but arrays of plain values stay on one line: "position": [0.0, 1.2, 0.0].
	void WritePretty(std::string& out, const Json& j, int indent)
	{
		const std::string pad(indent * 2, ' ');
		const std::string padInner((indent + 1) * 2, ' ');

		if (j.is_object() && !j.empty())
		{
			out += "{\n";
			size_t i = 0;
			for (auto it = j.begin(); it != j.end(); ++it, ++i)
			{
				out += padInner + Json(it.key()).dump() + ": ";
				WritePretty(out, it.value(), indent + 1);
				out += (i + 1 < j.size()) ? ",\n" : "\n";
			}
			out += pad + "}";
		}
		else if (j.is_array() && !j.empty())
		{
			const bool flat = std::all_of(j.begin(), j.end(), [](const Json& v) { return v.is_primitive(); });
			if (flat)
			{
				out += "[";
				for (size_t i = 0; i < j.size(); ++i)
				{
					out += (i ? ", " : "") + j[i].dump();
				}
				out += "]";
				return;
			}

			out += "[\n";
			for (size_t i = 0; i < j.size(); ++i)
			{
				out += padInner;
				WritePretty(out, j[i], indent + 1);
				out += (i + 1 < j.size()) ? ",\n" : "\n";
			}
			out += pad + "]";
		}
		else
		{
			out += j.dump();
		}
	}
}

// ------------------------------------------------------------------------------------------------
// Component registry (built-ins registered on first use)
// ------------------------------------------------------------------------------------------------

std::vector<SceneSerializer::ComponentHandler>& SceneSerializer::Handlers()
{
	static std::vector<ComponentHandler> handlers;
	static std::once_flag builtins;

	std::call_once(builtins, []()
	{
		auto add = [](ComponentHandler h) { handlers.push_back(std::move(h)); };

		// Transform: rotation stored in degrees (human-editable files).
		add({ "Transform",
			[](Entity e) { return e.HasComponent<TransformComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& t = e.GetComponent<TransformComponent>();
				j["position"] = Vec(t.Position);
				j["rotation"] = Vec(glm::degrees(t.Rotation));
				j["scale"] = Vec(t.Scale);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& t = e.GetComponent<TransformComponent>();
				t.Position = ReadVec3(j, "position", glm::vec3(0.0f));
				t.Rotation = glm::radians(ReadVec3(j, "rotation", glm::vec3(0.0f)));
				t.Scale = ReadVec3(j, "scale", glm::vec3(1.0f));
			} });

		add({ "Camera",
			[](Entity e) { return e.HasComponent<CameraComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<CameraComponent>();
				j["fovY"] = Num(glm::degrees(c.FovY));
				j["near"] = Num(c.Near);
				j["far"] = Num(c.Far);
				j["primary"] = c.Primary;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& c = e.SetComponent<CameraComponent>();
				c.FovY = glm::radians(j.value("fovY", 60.0f));
				c.Near = j.value("near", 0.1f);
				c.Far = j.value("far", 500.0f);
				c.Primary = j.value("primary", true);
			} });

		add({ "MeshRenderer",
			[](Entity e) { return e.HasComponent<MeshRendererComponent>(); },
			[](Entity e, Json& j)
			{
				// The mesh name needs the mesh library (context): Save() adds it.
				const auto& m = e.GetComponent<MeshRendererComponent>();
				j["color"] = Vec(m.Color);
				j["metallic"] = Num(m.Metallic);
				j["roughness"] = Num(m.Roughness);
				j["normalScale"] = Num(m.NormalScale);
				j["occlusionStrength"] = Num(m.OcclusionStrength);
				j["emissive"] = Vec(m.Emissive);
				j["emissiveStrength"] = Num(m.EmissiveStrength);
				if (m.Alpha != AlphaMode::Opaque) j["alphaMode"] = ToString(m.Alpha);
				if (m.Alpha == AlphaMode::Mask) j["alphaCutoff"] = Num(m.AlphaCutoff);
				if (m.DoubleSided) j["doubleSided"] = true;
				if (!m.Material.empty()) j["material"] = m.Material;
			},
			[](Entity e, const Json& j, const SceneSerializerContext& context)
			{
				auto& m = e.SetComponent<MeshRendererComponent>();
				m.Color = ReadVec4(j, "color", glm::vec4(1.0f));
				const std::string mesh = j.value("mesh", std::string());
				if (!mesh.empty())
				{
					m.MeshAsset = context.Meshes ? context.Meshes->Get(mesh) : nullptr;
					if (!m.MeshAsset)
					{
						CLOG_WARN("[Scene] '{}': unknown mesh '{}'", e.GetName(), mesh);
					}
				}
				const MaterialParams defaults;
				m.Metallic = j.value("metallic", defaults.Metallic);
				m.Roughness = j.value("roughness", defaults.Roughness);
				m.NormalScale = j.value("normalScale", defaults.NormalScale);
				m.OcclusionStrength = j.value("occlusionStrength", defaults.OcclusionStrength);
				m.Emissive = ReadVec3(j, "emissive", defaults.Emissive);
				m.EmissiveStrength = j.value("emissiveStrength", defaults.EmissiveStrength);
				m.Alpha = AlphaModeFromString(j.value("alphaMode", std::string()));
				m.AlphaCutoff = j.value("alphaCutoff", defaults.AlphaCutoff);
				m.DoubleSided = j.value("doubleSided", defaults.DoubleSided);
				m.Material = j.value("material", std::string());

				for (const MaterialTextureSlot& slot : kMaterialTextureSlots)
				{
					const std::string texture = j.value(slot.Key, std::string());
					if (texture.empty()) continue;
					Ref<RHITexture>& target = m.*slot.Member;
					target = context.Textures ? context.Textures->Get(texture) : nullptr;
					if (!target && context.Textures)
					{
						CLOG_WARN("[Scene] '{}': unknown texture '{}'", e.GetName(), texture);
					}
				}
			} });

		add({ "PointLight",
			[](Entity e) { return e.HasComponent<PointLightComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& l = e.GetComponent<PointLightComponent>();
				j["color"] = Vec(l.Color);
				j["intensity"] = Num(l.Intensity);
				j["range"] = Num(l.Range);
				if (l.CastShadows) j["castShadows"] = true;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const PointLightComponent defaults;
				auto& l = e.SetComponent<PointLightComponent>();
				l.Color = ReadVec3(j, "color", defaults.Color);
				l.Intensity = j.value("intensity", defaults.Intensity);
				l.Range = j.value("range", defaults.Range);
				l.CastShadows = j.value("castShadows", defaults.CastShadows);
			} });

		add({ "SpotLight",
			[](Entity e) { return e.HasComponent<SpotLightComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& l = e.GetComponent<SpotLightComponent>();
				j["color"] = Vec(l.Color);
				j["intensity"] = Num(l.Intensity);
				j["range"] = Num(l.Range);
				j["innerAngle"] = Num(glm::degrees(l.InnerAngle));   // degrees in files, like rotations
				j["outerAngle"] = Num(glm::degrees(l.OuterAngle));
				if (l.CastShadows) j["castShadows"] = true;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const SpotLightComponent defaults;
				auto& l = e.SetComponent<SpotLightComponent>();
				l.Color = ReadVec3(j, "color", defaults.Color);
				l.Intensity = j.value("intensity", defaults.Intensity);
				l.Range = j.value("range", defaults.Range);
				l.InnerAngle = glm::radians(j.value("innerAngle", glm::degrees(defaults.InnerAngle)));
				l.OuterAngle = glm::radians(j.value("outerAngle", glm::degrees(defaults.OuterAngle)));
				l.CastShadows = j.value("castShadows", defaults.CastShadows);
			} });

		add({ "AudioSource",
			[](Entity e) { return e.HasComponent<AudioSourceComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& a = e.GetComponent<AudioSourceComponent>();
				j["clip"] = a.Clip;
				j["volume"] = Num(a.Volume);
				j["pitch"] = Num(a.Pitch);
				j["loop"] = a.Loop;
				j["playOnStart"] = a.PlayOnStart;
				j["spatial"] = a.Spatial;
				j["minDistance"] = Num(a.MinDistance);
				j["maxDistance"] = Num(a.MaxDistance);
				if (a.LowPass < 20000.0f) j["lowPass"] = Num(a.LowPass);
				if (a.Reverb > 0.0f) j["reverb"] = Num(a.Reverb);
				if (a.HighPass > 20.0f) j["highPass"] = Num(a.HighPass);
				if (a.Echo > 0.0f) j["echo"] = Num(a.Echo);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const AudioSourceComponent defaults;
				auto& a = e.SetComponent<AudioSourceComponent>();
				a.Clip = j.value("clip", std::string());
				a.Volume = j.value("volume", defaults.Volume);
				a.Pitch = j.value("pitch", defaults.Pitch);
				a.Loop = j.value("loop", defaults.Loop);
				a.PlayOnStart = j.value("playOnStart", defaults.PlayOnStart);
				a.Spatial = j.value("spatial", defaults.Spatial);
				a.MinDistance = j.value("minDistance", defaults.MinDistance);
				a.MaxDistance = j.value("maxDistance", defaults.MaxDistance);
				a.LowPass = j.value("lowPass", defaults.LowPass);
				a.Reverb = j.value("reverb", defaults.Reverb);
				a.HighPass = j.value("highPass", defaults.HighPass);
				a.Echo = j.value("echo", defaults.Echo);
			} });

		add({ "Animation",
			[](Entity e) { return e.HasComponent<AnimationComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& a = e.GetComponent<AnimationComponent>();
				j["mode"] = a.Mode == AnimationComponent::PlayMode::Once ? "once" : a.Mode == AnimationComponent::PlayMode::PingPong ? "pingpong" : "loop";
				j["speed"] = Num(a.Speed);
				j["smooth"] = a.Smooth;
				j["playOnStart"] = a.PlayOnStart;
				Json keys = Json::array();
				for (const auto& k : a.Keys)
				{
					keys.push_back({ { "time", Num(k.Time) }, { "position", Vec(k.Position) },
						{ "rotation", Vec(glm::degrees(k.Rotation)) }, { "scale", Vec(k.Scale) } });
				}
				j["keys"] = std::move(keys);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const AnimationComponent d;
				auto& a = e.SetComponent<AnimationComponent>();
				const std::string mode = j.value("mode", std::string("loop"));
				a.Mode = mode == "once" ? AnimationComponent::PlayMode::Once : mode == "pingpong" ? AnimationComponent::PlayMode::PingPong : AnimationComponent::PlayMode::Loop;
				a.Speed = j.value("speed", d.Speed);
				a.Smooth = j.value("smooth", d.Smooth);
				a.PlayOnStart = j.value("playOnStart", d.PlayOnStart);
				for (const Json& k : j.value("keys", Json::array()))
				{
					AnimationComponent::Key key;
					key.Time = k.value("time", 0.0f);
					key.Position = ReadVec3(k, "position", glm::vec3(0.0f));
					key.Rotation = glm::radians(ReadVec3(k, "rotation", glm::vec3(0.0f)));
					key.Scale = ReadVec3(k, "scale", glm::vec3(1.0f));
					a.Keys.push_back(key);
				}
				std::sort(a.Keys.begin(), a.Keys.end(), [](const auto& x, const auto& y) { return x.Time < y.Time; });
			} });

		add({ "ParticleEmitter",
			[](Entity e) { return e.HasComponent<ParticleEmitterComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& p = e.GetComponent<ParticleEmitterComponent>();
				j["playing"] = p.Playing;
				j["loop"] = p.Loop;
				j["duration"] = Num(p.Duration);
				j["rate"] = Num(p.Rate);
				j["burst"] = p.Burst;
				j["maxParticles"] = p.MaxParticles;
				j["lifetime"] = Json::array({ Num(p.LifetimeMin), Num(p.LifetimeMax) });
				j["speed"] = Json::array({ Num(p.SpeedMin), Num(p.SpeedMax) });
				j["coneAngle"] = Num(p.ConeAngle);
				j["spawnRadius"] = Num(p.SpawnRadius);
				j["size"] = Json::array({ Num(p.SizeStart), Num(p.SizeEnd) });
				j["sizeRandom"] = Num(p.SizeRandom);
				j["spin"] = Num(p.Spin);
				j["colorStart"] = Vec(p.ColorStart);
				j["colorEnd"] = Vec(p.ColorEnd);
				j["intensity"] = Num(p.Intensity);
				j["gravity"] = Num(p.Gravity);
				j["drag"] = Num(p.Drag);
				j["additive"] = p.Additive;
				j["worldSpace"] = p.WorldSpace;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const ParticleEmitterComponent d;
				auto& p = e.SetComponent<ParticleEmitterComponent>();
				auto pair = [&](const char* key, float& a, float& b, float da, float db)
				{
					a = da; b = db;
					if (j.contains(key) && j[key].is_array() && j[key].size() >= 2) { a = j[key][0].get<float>(); b = j[key][1].get<float>(); }
				};
				p.Playing = j.value("playing", d.Playing);
				p.Loop = j.value("loop", d.Loop);
				p.Duration = j.value("duration", d.Duration);
				p.Rate = j.value("rate", d.Rate);
				p.Burst = j.value("burst", d.Burst);
				p.MaxParticles = j.value("maxParticles", d.MaxParticles);
				pair("lifetime", p.LifetimeMin, p.LifetimeMax, d.LifetimeMin, d.LifetimeMax);
				pair("speed", p.SpeedMin, p.SpeedMax, d.SpeedMin, d.SpeedMax);
				p.ConeAngle = j.value("coneAngle", d.ConeAngle);
				p.SpawnRadius = j.value("spawnRadius", d.SpawnRadius);
				pair("size", p.SizeStart, p.SizeEnd, d.SizeStart, d.SizeEnd);
				p.SizeRandom = j.value("sizeRandom", d.SizeRandom);
				p.Spin = j.value("spin", d.Spin);
				p.ColorStart = ReadVec4(j, "colorStart", d.ColorStart);
				p.ColorEnd = ReadVec4(j, "colorEnd", d.ColorEnd);
				p.Intensity = j.value("intensity", d.Intensity);
				p.Gravity = j.value("gravity", d.Gravity);
				p.Drag = j.value("drag", d.Drag);
				p.Additive = j.value("additive", d.Additive);
				p.WorldSpace = j.value("worldSpace", d.WorldSpace);
			} });

		add({ "Joint",
			[](Entity e) { return e.HasComponent<JointComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<JointComponent>();
				j["type"] = c.Type == JointComponent::Kind::Rope ? "rope" : c.Type == JointComponent::Kind::Spring ? "spring" :
					c.Type == JointComponent::Kind::Hinge ? "hinge" : c.Type == JointComponent::Kind::Slider ? "slider" : "ball";
				if (c.Connected) j["connected"] = std::to_string(c.Connected);
				j["anchor"] = Vec(c.Anchor);
				j["connectedAnchor"] = Vec(c.ConnectedAnchor);
				j["length"] = Num(c.Length);
				j["stiffness"] = Num(c.Stiffness);
				j["damping"] = Num(c.Damping);
				j["autoConfigure"] = c.AutoConfigure;
				if (c.Type == JointComponent::Kind::Hinge || c.Type == JointComponent::Kind::Slider)
				{
					j["axis"] = Vec(c.Axis);
					j["useLimits"] = c.UseLimits;
					if (c.Type == JointComponent::Kind::Hinge)
					{
						j["lowerAngle"] = Num(c.LowerAngle);
						j["upperAngle"] = Num(c.UpperAngle);
					}
					else
					{
						j["lowerDistance"] = Num(c.LowerDistance);
						j["upperDistance"] = Num(c.UpperDistance);
					}
					j["useMotor"] = c.UseMotor;
					j["motorSpeed"] = Num(c.MotorSpeed);
					j["motorTorque"] = Num(c.MotorTorque);
				}
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const JointComponent d;
				auto& c = e.SetComponent<JointComponent>();
				const std::string type = j.value("type", std::string("ball"));
				c.Type = type == "rope" ? JointComponent::Kind::Rope : type == "spring" ? JointComponent::Kind::Spring :
					type == "hinge" ? JointComponent::Kind::Hinge : type == "slider" ? JointComponent::Kind::Slider : JointComponent::Kind::Ball;
				c.Connected = j.contains("connected") ? ParseId(j["connected"]) : 0;
				c.Anchor = ReadVec3(j, "anchor", d.Anchor);
				c.ConnectedAnchor = ReadVec3(j, "connectedAnchor", d.ConnectedAnchor);
				c.Length = j.value("length", d.Length);
				c.Stiffness = j.value("stiffness", d.Stiffness);
				c.Damping = j.value("damping", d.Damping);
				c.AutoConfigure = j.value("autoConfigure", d.AutoConfigure);
				c.Axis = ReadVec3(j, "axis", d.Axis);
				c.UseLimits = j.value("useLimits", d.UseLimits);
				c.LowerAngle = j.value("lowerAngle", d.LowerAngle);
				c.UpperAngle = j.value("upperAngle", d.UpperAngle);
				c.LowerDistance = j.value("lowerDistance", d.LowerDistance);
				c.UpperDistance = j.value("upperDistance", d.UpperDistance);
				c.UseMotor = j.value("useMotor", d.UseMotor);
				c.MotorSpeed = j.value("motorSpeed", d.MotorSpeed);
				c.MotorTorque = j.value("motorTorque", d.MotorTorque);
			} });

		add({ "Animator",
			[](Entity e) { return e.HasComponent<AnimatorComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& a = e.GetComponent<AnimatorComponent>();
				j["model"] = a.ModelPath;
				if (!a.Clip.empty()) j["clip"] = a.Clip;
				j["playOnStart"] = a.PlayOnStart;
				j["loop"] = a.Loop;
				j["speed"] = Num(a.Speed);
				j["crossFade"] = Num(a.CrossFadeTime);
				Json nodes = Json::array();
				for (uint64 id : a.Nodes) nodes.push_back(std::to_string(id));
				j["nodes"] = nodes;
				if (!a.Parameters.empty())
				{
					j["parameters"] = Json::object();
					for (const auto& [name, value] : a.Parameters) j["parameters"][name] = Num(value);
				}
				for (const AnimatorBlendTree& tree : a.BlendTrees)
				{
					Json t = { { "name", tree.Name }, { "parameter", tree.ParameterX } };
					if (!tree.ParameterY.empty()) t["parameterY"] = tree.ParameterY;
					t["clips"] = Json::array();
					for (const AnimatorBlendTree::Entry& entry : tree.Clips)
					{
						Json c = { { "clip", entry.Clip }, { "x", Num(entry.X) } };
						if (!tree.ParameterY.empty()) c["y"] = Num(entry.Y);
						t["clips"].push_back(c);
					}
					j["blendTrees"].push_back(t);
				}
				if (!a.States.empty())
				{
					auto point = [](const glm::vec2& p) { return Json::array({ Num(p.x), Num(p.y) }); };
					Json machine = { { "entry", a.EntryState }, { "anyState", point(a.AnyStatePosition) } };
					for (const AnimatorState& state : a.States)
					{
						machine["states"].push_back({ { "name", state.Name }, { "motion", state.Motion }, { "speed", Num(state.Speed) }, { "loop", state.Loop }, { "position", point(state.Position) } });
					}
					for (const AnimatorTransition& transition : a.Transitions)
					{
						Json t = { { "from", transition.From }, { "to", transition.To }, { "duration", Num(transition.Duration) } };
						if (transition.ExitTime >= 0.0f) t["exitTime"] = Num(transition.ExitTime);
						for (const AnimatorCondition& condition : transition.Conditions)
						{
							Json c = { { "parameter", condition.Parameter }, { "is", kConditionNames[static_cast<size_t>(condition.Is)] } };
							if (condition.Is == AnimatorCondition::Test::Greater || condition.Is == AnimatorCondition::Test::Less) c["value"] = Num(condition.Value);
							t["conditions"].push_back(c);
						}
						machine["transitions"].push_back(t);
					}
					j["stateMachine"] = machine;
				}
				if (a.RootMotion) j["rootMotion"] = true;
				if (a.RootMotionTurns) j["rootMotionTurns"] = true;
				for (const AnimatorEvent& event : a.Events) j["events"].push_back({ { "clip", event.Clip }, { "time", Num(event.Time) }, { "name", event.Name } });
				for (const AnimatorIK& ik : a.IK)
				{
					const AnimatorIK d;
					Json k = { { "bone", ik.Bone }, { "does", kIKNames[static_cast<size_t>(ik.Does)] }, { "weight", Num(ik.Weight) } };
					if (ik.Target) k["target"] = std::to_string(ik.Target);
					if (ik.Distance != d.Distance) k["distance"] = Num(ik.Distance);
					if (ik.Limit != d.Limit) k["limit"] = Num(ik.Limit);
					j["ik"].push_back(k);
				}
				for (const AnimatorLayer& layer : a.Layers)
				{
					Json l = { { "name", layer.Name }, { "motion", layer.Motion }, { "weight", Num(layer.Weight) }, { "loop", layer.Loop }, { "speed", Num(layer.Speed) } };
					if (!layer.Mask.empty()) l["mask"] = layer.Mask;
					if (layer.Additive) l["additive"] = true;
					if (layer.PlayOnStart) l["playOnStart"] = true;
					j["layers"].push_back(l);
				}
			},
			[](Entity e, const Json& j, const SceneSerializerContext& context)
			{
				const AnimatorComponent d;
				auto& a = e.SetComponent<AnimatorComponent>();
				a.ModelPath = j.value("model", std::string());
				a.Clip = j.value("clip", std::string());
				a.PlayOnStart = j.value("playOnStart", d.PlayOnStart);
				a.Loop = j.value("loop", d.Loop);
				a.Speed = j.value("speed", d.Speed);
				a.CrossFadeTime = j.value("crossFade", d.CrossFadeTime);
				a.Nodes.clear();
				if (j.contains("nodes") && j["nodes"].is_array())
					for (const Json& id : j["nodes"]) a.Nodes.push_back(ParseId(id));
				if (j.contains("parameters") && j["parameters"].is_object())
				{
					for (auto it = j["parameters"].begin(); it != j["parameters"].end(); ++it) if (it.value().is_number()) a.Parameters[it.key()] = it.value().get<float>();
				}
				if (j.contains("blendTrees") && j["blendTrees"].is_array())
				{
					for (const Json& t : j["blendTrees"])
					{
						AnimatorBlendTree tree;
						tree.Name = t.value("name", std::string());
						tree.ParameterX = t.value("parameter", tree.ParameterX);
						tree.ParameterY = t.value("parameterY", std::string());
						if (t.contains("clips") && t["clips"].is_array())
							for (const Json& c : t["clips"]) tree.Clips.push_back({ c.value("clip", std::string()), c.value("x", 0.0f), c.value("y", 0.0f) });
						a.BlendTrees.push_back(std::move(tree));
					}
				}
				if (j.contains("stateMachine") && j["stateMachine"].is_object())
				{
					const Json& machine = j["stateMachine"];
					auto point = [](const Json& from, const char* key, glm::vec2& p)
					{
						if (from.contains(key) && from[key].is_array() && from[key].size() == 2) p = { from[key][0].get<float>(), from[key][1].get<float>() };
					};
					a.EntryState = machine.value("entry", std::string());
					point(machine, "anyState", a.AnyStatePosition);
					if (machine.contains("states") && machine["states"].is_array())
					{
						for (const Json& s : machine["states"])
						{
							AnimatorState state;
							state.Name = s.value("name", std::string());
							state.Motion = s.value("motion", std::string());
							state.Speed = s.value("speed", 1.0f);
							state.Loop = s.value("loop", true);
							point(s, "position", state.Position);
							a.States.push_back(std::move(state));
						}
					}
					if (machine.contains("transitions") && machine["transitions"].is_array())
					{
						for (const Json& t : machine["transitions"])
						{
							AnimatorTransition transition;
							transition.From = t.value("from", std::string());
							transition.To = t.value("to", std::string());
							transition.Duration = t.value("duration", transition.Duration);
							transition.ExitTime = t.value("exitTime", -1.0f);
							if (t.contains("conditions") && t["conditions"].is_array())
							{
								for (const Json& c : t["conditions"])
								{
									AnimatorCondition condition;
									condition.Parameter = c.value("parameter", std::string());
									const std::string is = c.value("is", std::string("on"));
									for (size_t k = 0; k < std::size(kConditionNames); ++k) if (is == kConditionNames[k]) condition.Is = static_cast<AnimatorCondition::Test>(k);
									condition.Value = c.value("value", 0.0f);
									transition.Conditions.push_back(std::move(condition));
								}
							}
							a.Transitions.push_back(std::move(transition));
						}
					}
				}
				a.RootMotion = j.value("rootMotion", false);
				a.RootMotionTurns = j.value("rootMotionTurns", false);
				if (j.contains("events") && j["events"].is_array())
				{
					for (const Json& event : j["events"]) a.Events.push_back({ event.value("clip", std::string()), event.value("time", 0.0f), event.value("name", std::string()) });
				}
				if (j.contains("ik") && j["ik"].is_array())
				{
					for (const Json& k : j["ik"])
					{
						AnimatorIK ik;
						ik.Bone = k.value("bone", std::string());
						const std::string does = k.value("does", std::string());
						for (size_t i = 0; i < std::size(kIKNames); ++i) if (does == kIKNames[i]) ik.Does = static_cast<AnimatorIK::Kind>(i);
						ik.Weight = k.value("weight", ik.Weight);
						if (k.contains("target")) ik.Target = ParseId(k["target"]);
						ik.Distance = k.value("distance", ik.Distance);
						ik.Limit = k.value("limit", ik.Limit);
						a.IK.push_back(std::move(ik));
					}
				}
				if (j.contains("layers") && j["layers"].is_array())
				{
					for (const Json& l : j["layers"])
					{
						AnimatorLayer layer;
						layer.Name = l.value("name", std::string());
						layer.Motion = l.value("motion", std::string());
						layer.Mask = l.value("mask", std::string());
						layer.Weight = l.value("weight", layer.Weight);
						layer.Additive = l.value("additive", false);
						layer.Loop = l.value("loop", true);
						layer.PlayOnStart = l.value("playOnStart", false);
						layer.Speed = l.value("speed", 1.0f);
						a.Layers.push_back(std::move(layer));
					}
				}
				if (context.LoadClips && !a.ModelPath.empty()) a.Clips = context.LoadClips(a.ModelPath);
			} });

		add({ "MorphTargets",
			[](Entity e) { return e.HasComponent<MorphTargetsComponent>(); },
			[](Entity e, Json& j)
			{
				j["weights"] = Json::array();
				for (float weight : e.GetComponent<MorphTargetsComponent>().Weights) j["weights"].push_back(Num(weight));
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& morph = e.SetComponent<MorphTargetsComponent>();
				morph.Weights.clear();
				if (j.contains("weights") && j["weights"].is_array())
					for (const Json& weight : j["weights"]) morph.Weights.push_back(weight.is_number() ? weight.get<float>() : 0.0f);
			} });

		add({ "SkinnedMesh",
			[](Entity e) { return e.HasComponent<SkinnedMeshComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& s = e.GetComponent<SkinnedMeshComponent>();
				Json joints = Json::array(), binds = Json::array();
				for (uint64 id : s.Joints) joints.push_back(std::to_string(id));
				for (const glm::mat4& m : s.InverseBind)
				{
					Json values = Json::array();
					for (int i = 0; i < 16; ++i) values.push_back(Num(glm::value_ptr(m)[i]));
					binds.push_back(values);
				}
				j["joints"] = joints;
				j["inverseBind"] = binds;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& s = e.SetComponent<SkinnedMeshComponent>();
				s.Joints.clear();
				s.InverseBind.clear();
				if (j.contains("joints") && j["joints"].is_array())
					for (const Json& id : j["joints"]) s.Joints.push_back(ParseId(id));
				if (j.contains("inverseBind") && j["inverseBind"].is_array())
				{
					for (const Json& values : j["inverseBind"])
					{
						glm::mat4 m(1.0f);
						if (values.is_array() && values.size() == 16)
							for (int i = 0; i < 16; ++i) glm::value_ptr(m)[i] = values[size_t(i)].get<float>();
						s.InverseBind.push_back(m);
					}
				}
				s.InverseBind.resize(s.Joints.size(), glm::mat4(1.0f));
			} });

		add({ "Rigidbody",
			[](Entity e) { return e.HasComponent<RigidbodyComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& r = e.GetComponent<RigidbodyComponent>();
				j["type"] = r.Type == BodyType::Static ? "static" : r.Type == BodyType::Kinematic ? "kinematic" : "dynamic";
				j["mass"] = Num(r.Mass);
				j["gravityScale"] = Num(r.GravityScale);
				j["restitution"] = Num(r.Restitution);
				j["friction"] = Num(r.Friction);
				j["linearDamping"] = Num(r.LinearDamping);
				j["angularDamping"] = Num(r.AngularDamping);
				if (r.FreezeRotation) j["freezeRotation"] = true;
				if (r.Continuous) j["continuous"] = true;
				if (r.Buoyancy != 1.0f) j["buoyancy"] = Num(r.Buoyancy);
				if (r.Velocity != glm::vec3(0.0f)) j["velocity"] = Vec(r.Velocity);   // a starting speed
				if (r.AngularVelocity != glm::vec3(0.0f)) j["angularVelocity"] = Vec(r.AngularVelocity);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const RigidbodyComponent defaults;
				auto& r = e.SetComponent<RigidbodyComponent>();
				const std::string type = j.value("type", std::string("dynamic"));
				r.Type = type == "static" ? BodyType::Static : type == "kinematic" ? BodyType::Kinematic : BodyType::Dynamic;
				r.Mass = j.value("mass", defaults.Mass);
				r.GravityScale = j.value("gravityScale", defaults.GravityScale);
				r.Restitution = j.value("restitution", defaults.Restitution);
				r.Friction = j.value("friction", defaults.Friction);
				r.LinearDamping = j.value("linearDamping", defaults.LinearDamping);
				r.AngularDamping = j.value("angularDamping", defaults.AngularDamping);
				r.FreezeRotation = j.value("freezeRotation", false);
				r.Continuous = j.value("continuous", false);
				r.Buoyancy = j.value("buoyancy", 1.0f);
				r.Velocity = ReadVec3(j, "velocity", glm::vec3(0.0f));
				r.AngularVelocity = ReadVec3(j, "angularVelocity", glm::vec3(0.0f));
			} });

		add({ "BoxCollider",
			[](Entity e) { return e.HasComponent<BoxColliderComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<BoxColliderComponent>();
				j["size"] = Vec(c.Size);
				j["offset"] = Vec(c.Offset);
				if (c.IsTrigger) j["trigger"] = true;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& c = e.SetComponent<BoxColliderComponent>();
				c.Size = ReadVec3(j, "size", glm::vec3(1.0f));
				c.Offset = ReadVec3(j, "offset", glm::vec3(0.0f));
				c.IsTrigger = j.value("trigger", false);
			} });

		add({ "MeshCollider",
			[](Entity e) { return e.HasComponent<MeshColliderComponent>(); },
			[](Entity e, Json& j)
			{
				j = Json::object();
				if (e.GetComponent<MeshColliderComponent>().DoubleSided) j["doubleSided"] = true;
				if (e.GetComponent<MeshColliderComponent>().Convex) j["convex"] = true;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				e.SetComponent<MeshColliderComponent>().DoubleSided = j.value("doubleSided", false);
				e.GetComponent<MeshColliderComponent>().Convex = j.value("convex", false);
			} });

		add({ "CapsuleCollider",
			[](Entity e) { return e.HasComponent<CapsuleColliderComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<CapsuleColliderComponent>();
				j["radius"] = Num(c.Radius);
				j["height"] = Num(c.Height);
				j["offset"] = Vec(c.Offset);
				if (c.IsTrigger) j["trigger"] = true;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const CapsuleColliderComponent defaults;
				auto& c = e.SetComponent<CapsuleColliderComponent>();
				c.Radius = j.value("radius", defaults.Radius);
				c.Height = j.value("height", defaults.Height);
				c.Offset = ReadVec3(j, "offset", glm::vec3(0.0f));
				c.IsTrigger = j.value("trigger", false);
			} });

		add({ "RotatingMovement",
			[](Entity e) { return e.HasComponent<RotatingMovementComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<RotatingMovementComponent>();
				j["rate"] = Vec(c.RotationRate);
				j["local"] = c.LocalSpace;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const RotatingMovementComponent d;
				auto& c = e.SetComponent<RotatingMovementComponent>();
				c.RotationRate = ReadVec3(j, "rate", d.RotationRate);
				c.LocalSpace = j.value("local", d.LocalSpace);
			} });

		add({ "ProjectileMovement",
			[](Entity e) { return e.HasComponent<ProjectileMovementComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<ProjectileMovementComponent>();
				j["initialSpeed"] = Num(c.InitialSpeed);
				j["maxSpeed"] = Num(c.MaxSpeed);
				j["gravityScale"] = Num(c.GravityScale);
				j["bounce"] = c.ShouldBounce;
				j["bounciness"] = Num(c.Bounciness);
				j["friction"] = Num(c.Friction);
				j["stopSpeed"] = Num(c.StopSpeed);
				j["radius"] = Num(c.Radius);
				j["rotationFollowsVelocity"] = c.RotationFollowsVelocity;
				j["lifetime"] = Num(c.Lifetime);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const ProjectileMovementComponent d;
				auto& c = e.SetComponent<ProjectileMovementComponent>();
				c.InitialSpeed = j.value("initialSpeed", d.InitialSpeed);
				c.MaxSpeed = j.value("maxSpeed", d.MaxSpeed);
				c.GravityScale = j.value("gravityScale", d.GravityScale);
				c.ShouldBounce = j.value("bounce", d.ShouldBounce);
				c.Bounciness = j.value("bounciness", d.Bounciness);
				c.Friction = j.value("friction", d.Friction);
				c.StopSpeed = j.value("stopSpeed", d.StopSpeed);
				c.Radius = j.value("radius", d.Radius);
				c.RotationFollowsVelocity = j.value("rotationFollowsVelocity", d.RotationFollowsVelocity);
				c.Lifetime = j.value("lifetime", d.Lifetime);
			} });

		add({ "SpringArm",
			[](Entity e) { return e.HasComponent<SpringArmComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<SpringArmComponent>();
				j["length"] = Num(c.TargetArmLength);
				j["targetOffset"] = Vec(c.TargetOffset);
				j["socketOffset"] = Vec(c.SocketOffset);
				j["collision"] = c.DoCollisionTest;
				j["probeSize"] = Num(c.ProbeSize);
				j["lag"] = c.EnableLag;
				j["lagSpeed"] = Num(c.LagSpeed);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const SpringArmComponent d;
				auto& c = e.SetComponent<SpringArmComponent>();
				c.TargetArmLength = j.value("length", d.TargetArmLength);
				c.TargetOffset = ReadVec3(j, "targetOffset", d.TargetOffset);
				c.SocketOffset = ReadVec3(j, "socketOffset", d.SocketOffset);
				c.DoCollisionTest = j.value("collision", d.DoCollisionTest);
				c.ProbeSize = j.value("probeSize", d.ProbeSize);
				c.EnableLag = j.value("lag", d.EnableLag);
				c.LagSpeed = j.value("lagSpeed", d.LagSpeed);
			} });

		add({ "Trail",
			[](Entity e) { return e.HasComponent<TrailComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<TrailComponent>();
				j["lifetime"] = Num(c.Lifetime);
				j["minDistance"] = Num(c.MinDistance);
				j["widthStart"] = Num(c.WidthStart);
				j["widthEnd"] = Num(c.WidthEnd);
				j["colorStart"] = Vec(c.ColorStart);
				j["colorEnd"] = Vec(c.ColorEnd);
				j["intensity"] = Num(c.Intensity);
				j["additive"] = c.Additive;
				j["emitting"] = c.Emitting;
				j["offset"] = Vec(c.Offset);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const TrailComponent d;
				auto& c = e.SetComponent<TrailComponent>();
				c.Lifetime = j.value("lifetime", d.Lifetime);
				c.MinDistance = j.value("minDistance", d.MinDistance);
				c.WidthStart = j.value("widthStart", d.WidthStart);
				c.WidthEnd = j.value("widthEnd", d.WidthEnd);
				c.ColorStart = ReadVec4(j, "colorStart", d.ColorStart);
				c.ColorEnd = ReadVec4(j, "colorEnd", d.ColorEnd);
				c.Intensity = j.value("intensity", d.Intensity);
				c.Additive = j.value("additive", d.Additive);
				c.Emitting = j.value("emitting", d.Emitting);
				c.Offset = ReadVec3(j, "offset", d.Offset);
			} });

		add({ "Spline",
			[](Entity e) { return e.HasComponent<SplineComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<SplineComponent>();
				Json points = Json::array();
				for (const glm::vec3& p : c.Points) points.push_back(Vec(p));
				j["points"] = points;
				j["closed"] = c.Closed;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& c = e.SetComponent<SplineComponent>();
				if (j.contains("points") && j["points"].is_array())
				{
					c.Points.clear();
					for (const Json& p : j["points"])
						if (p.is_array() && p.size() == 3) c.Points.push_back({ p[0].get<float>(), p[1].get<float>(), p[2].get<float>() });
				}
				c.Closed = j.value("closed", false);
			} });

		add({ "SplineFollower",
			[](Entity e) { return e.HasComponent<SplineFollowerComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<SplineFollowerComponent>();
				if (c.Spline) j["spline"] = std::to_string(c.Spline);
				j["speed"] = Num(c.Speed);
				j["repeat"] = c.Repeat == SplineFollowerComponent::Mode::PingPong ? "pingpong" : c.Repeat == SplineFollowerComponent::Mode::Once ? "once" : "loop";
				j["orient"] = c.OrientToPath;
				j["startDistance"] = Num(c.StartDistance);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const SplineFollowerComponent d;
				auto& c = e.SetComponent<SplineFollowerComponent>();
				c.Spline = j.contains("spline") ? ParseId(j["spline"]) : 0;
				c.Speed = j.value("speed", d.Speed);
				const std::string repeat = j.value("repeat", std::string("loop"));
				c.Repeat = repeat == "pingpong" ? SplineFollowerComponent::Mode::PingPong : repeat == "once" ? SplineFollowerComponent::Mode::Once : SplineFollowerComponent::Mode::Loop;
				c.OrientToPath = j.value("orient", d.OrientToPath);
				c.StartDistance = j.value("startDistance", d.StartDistance);
			} });

		add({ "RadialForce",
			[](Entity e) { return e.HasComponent<RadialForceComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<RadialForceComponent>();
				j["radius"] = Num(c.Radius);
				j["impulse"] = Num(c.ImpulseStrength);
				j["velocityChange"] = c.VelocityChange;
				j["force"] = Num(c.ForceStrength);
				j["falloff"] = c.Decay == RadialForceComponent::Falloff::Constant ? "constant" : "linear";
				j["fireOnStart"] = c.FireOnStart;
				j["repeat"] = Num(c.RepeatInterval);
				j["upwardBias"] = Num(c.UpwardBias);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const RadialForceComponent d;
				auto& c = e.SetComponent<RadialForceComponent>();
				c.Radius = j.value("radius", d.Radius);
				c.ImpulseStrength = j.value("impulse", d.ImpulseStrength);
				c.VelocityChange = j.value("velocityChange", d.VelocityChange);
				c.ForceStrength = j.value("force", d.ForceStrength);
				c.Decay = j.value("falloff", std::string("linear")) == "constant" ? RadialForceComponent::Falloff::Constant : RadialForceComponent::Falloff::Linear;
				c.FireOnStart = j.value("fireOnStart", d.FireOnStart);
				c.RepeatInterval = j.value("repeat", d.RepeatInterval);
				c.UpwardBias = j.value("upwardBias", d.UpwardBias);
			} });

		add({ "TextRender",
			[](Entity e) { return e.HasComponent<TextRenderComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<TextRenderComponent>();
				j["text"] = c.Text;
				j["size"] = Num(c.Size);
				j["color"] = Vec(c.Color);
				j["intensity"] = Num(c.Intensity);
				j["align"] = c.Align == TextRenderComponent::Alignment::Left ? "left" : c.Align == TextRenderComponent::Alignment::Right ? "right" : "center";
				j["faceCamera"] = c.FaceCamera;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const TextRenderComponent d;
				auto& c = e.SetComponent<TextRenderComponent>();
				c.Text = j.value("text", d.Text);
				c.Size = j.value("size", d.Size);
				c.Color = ReadVec4(j, "color", d.Color);
				c.Intensity = j.value("intensity", d.Intensity);
				const std::string align = j.value("align", std::string("center"));
				c.Align = align == "left" ? TextRenderComponent::Alignment::Left : align == "right" ? TextRenderComponent::Alignment::Right : TextRenderComponent::Alignment::Center;
				c.FaceCamera = j.value("faceCamera", d.FaceCamera);
			} });

		add({ "Terrain",
			[](Entity e) { return e.HasComponent<TerrainComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<TerrainComponent>();
				j["size"] = Num(c.Size);
				j["resolution"] = c.Resolution;
				j["height"] = Num(c.Height);
				j["textureTiling"] = Num(c.TextureTiling);
				j["collides"] = c.Collides;
				// Heights as 16-bit values (1/65535 of Height: well under a millimetre for usual
				// terrains), little-endian, in base64: about 44 KB for 129 x 129.
				const size_t count = size_t(c.Resolution) * c.Resolution;
				if (c.Heights.size() == count)
				{
					std::string bytes(count * 2, '\0');
					for (size_t i = 0; i < count; ++i)
					{
						const auto v = static_cast<uint16>(std::lround(std::clamp(c.Heights[i], 0.0f, 1.0f) * 65535.0f));
						bytes[i * 2] = static_cast<char>(v & 0xFF);
						bytes[i * 2 + 1] = static_cast<char>(v >> 8);
					}
					j["heights"] = EncodeBase64(bytes);
				}
				// Painted layers (their textures are written with the context, WriteComponent).
				if (!c.Layers.empty())
				{
					Json layers = Json::array();
					for (const TerrainComponent::Layer& layer : c.Layers)
					{
						layers.push_back({ { "name", layer.Name }, { "color", Vec(layer.Color) }, { "roughness", Num(layer.Roughness) }, { "tiling", Num(layer.Tiling) } });
					}
					j["layers"] = std::move(layers);
					if (c.Paint.size() == count)
					{
						std::string bytes(count * 4, char(0));   // 8 bits per layer
						for (size_t i = 0; i < count; ++i)
						{
							for (int k = 0; k < 4; ++k) bytes[i * 4 + size_t(k)] = static_cast<char>(static_cast<uint8>(std::lround(std::clamp(c.Paint[i][k], 0.0f, 1.0f) * 255.0f)));
						}
						j["paint"] = EncodeBase64(bytes);
					}
				}
			},
			[](Entity e, const Json& j, const SceneSerializerContext& context)
			{
				const TerrainComponent d;
				auto& c = e.SetComponent<TerrainComponent>();
				c.Size = j.value("size", d.Size);
				c.Resolution = std::clamp(j.value("resolution", d.Resolution), 2u, 1025u);
				c.Height = j.value("height", d.Height);
				c.TextureTiling = j.value("textureTiling", d.TextureTiling);
				c.Collides = j.value("collides", d.Collides);
				const size_t count = size_t(c.Resolution) * c.Resolution;
				c.Heights.assign(count, 0.0f);
				const std::string bytes = DecodeBase64(j.value("heights", std::string()));
				if (bytes.size() == count * 2)
				{
					for (size_t i = 0; i < count; ++i)
					{
						const uint16 v = static_cast<uint16>(static_cast<uint8>(bytes[i * 2]) | (static_cast<uint8>(bytes[i * 2 + 1]) << 8));
						c.Heights[i] = static_cast<float>(v) / 65535.0f;
					}
				}
				if (j.contains("layers"))
				{
					for (const Json& data : j["layers"])
					{
						if (c.Layers.size() == TerrainComponent::MaxLayers) break;
						TerrainComponent::Layer layer;
						layer.Name = data.value("name", layer.Name);
						layer.Color = ReadVec3(data, "color", layer.Color);
						layer.Roughness = data.value("roughness", layer.Roughness);
						layer.Tiling = data.value("tiling", layer.Tiling);
						const std::string texture = data.value("texture", std::string());
						if (!texture.empty())
						{
							layer.Texture = context.Textures ? context.Textures->Get(texture) : nullptr;
							if (!layer.Texture) CLOG_WARN("[Scene] '{}': unknown texture '{}'", e.GetName(), texture);
						}
						c.Layers.push_back(std::move(layer));
					}
					const std::string paint = DecodeBase64(j.value("paint", std::string()));
					if (paint.size() == count * 4)
					{
						c.Paint.resize(count);
						for (size_t i = 0; i < count; ++i)
						{
							for (int k = 0; k < 4; ++k) c.Paint[i][k] = static_cast<float>(static_cast<uint8>(paint[i * 4 + size_t(k)])) / 255.0f;
						}
					}
				}
				++c.Version;
			} });

		add({ "Water",
			[](Entity e) { return e.HasComponent<WaterComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<WaterComponent>();
				j["size"] = Json::array({ Num(c.Size.x), Num(c.Size.y) });
				j["shallowColor"] = Vec(c.ShallowColor);
				j["deepColor"] = Vec(c.DeepColor);
				j["clarity"] = Num(c.Clarity);
				j["foam"] = Num(c.Foam);
				j["waveHeight"] = Num(c.WaveHeight);
				j["waveLength"] = Num(c.WaveLength);
				j["waveSpeed"] = Num(c.WaveSpeed);
				j["ripples"] = Num(c.Ripples);
				j["buoyancy"] = Num(c.Buoyancy);
				j["drag"] = Num(c.Drag);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& c = e.SetComponent<WaterComponent>();
				if (j.contains("size") && j["size"].is_array() && j["size"].size() == 2) c.Size = { j["size"][0].get<float>(), j["size"][1].get<float>() };
				c.ShallowColor = ReadVec3(j, "shallowColor", c.ShallowColor);
				c.DeepColor = ReadVec3(j, "deepColor", c.DeepColor);
				c.Clarity = j.value("clarity", c.Clarity);
				c.Foam = j.value("foam", c.Foam);
				c.WaveHeight = j.value("waveHeight", c.WaveHeight);
				c.WaveLength = j.value("waveLength", c.WaveLength);
				c.WaveSpeed = j.value("waveSpeed", c.WaveSpeed);
				c.Ripples = j.value("ripples", c.Ripples);
				c.Buoyancy = j.value("buoyancy", c.Buoyancy);
				c.Drag = j.value("drag", c.Drag);
			} });

		add({ "Foliage",
			[](Entity e) { return e.HasComponent<FoliageComponent>(); },
			[](Entity e, Json& j)
			{
				Json types = Json::array();   // (meshes and textures are written with the context, WriteComponent)
				for (const FoliageComponent::Type& t : e.GetComponent<FoliageComponent>().Types)
				{
					types.push_back({ { "name", t.Name }, { "color", Vec(t.Color) }, { "roughness", Num(t.Roughness) }, { "alphaCutoff", Num(t.AlphaCutoff) },
						{ "density", Num(t.Density) }, { "minScale", Num(t.MinScale) }, { "maxScale", Num(t.MaxScale) }, { "maxSlope", Num(t.MaxSlope) },
						{ "ground", t.Ground }, { "sway", Num(t.Sway) }, { "viewDistance", Num(t.ViewDistance) }, { "alignToGround", t.AlignToGround },
						{ "castShadows", t.CastShadows }, { "seed", t.Seed },
						{ "collisionRadius", Num(t.CollisionRadius) }, { "collisionHeight", Num(t.CollisionHeight) } });
				}
				j["types"] = std::move(types);
			},
			[](Entity e, const Json& j, const SceneSerializerContext& context)
			{
				auto& c = e.SetComponent<FoliageComponent>();
				if (!j.contains("types")) return;
				for (const Json& data : j["types"])
				{
					FoliageComponent::Type t;
					t.Name = data.value("name", t.Name);
					t.Color = ReadVec3(data, "color", t.Color);
					t.Roughness = data.value("roughness", t.Roughness);
					t.AlphaCutoff = data.value("alphaCutoff", t.AlphaCutoff);
					t.Density = data.value("density", t.Density);
					t.MinScale = data.value("minScale", t.MinScale);
					t.MaxScale = data.value("maxScale", t.MaxScale);
					t.MaxSlope = data.value("maxSlope", t.MaxSlope);
					t.Ground = std::clamp(data.value("ground", t.Ground), -2, 3);
					t.Sway = data.value("sway", t.Sway);
					t.ViewDistance = data.value("viewDistance", t.ViewDistance);
					t.AlignToGround = data.value("alignToGround", t.AlignToGround);
					t.CastShadows = data.value("castShadows", t.CastShadows);
					t.Seed = data.value("seed", t.Seed);
					t.CollisionRadius = data.value("collisionRadius", t.CollisionRadius);
					t.CollisionHeight = data.value("collisionHeight", t.CollisionHeight);
					const std::string mesh = data.value("mesh", std::string()), texture = data.value("texture", std::string());
					if (!mesh.empty() && context.Meshes) t.MeshAsset = context.Meshes->Get(mesh);
					if (!mesh.empty() && !t.MeshAsset) CLOG_WARN("[Scene] '{}': unknown mesh '{}'", e.GetName(), mesh);
					if (!texture.empty() && context.Textures) t.Texture = context.Textures->Get(texture);
					c.Types.push_back(std::move(t));
				}
			} });

		add({ "Billboard",
			[](Entity e) { return e.HasComponent<BillboardComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<BillboardComponent>();
				j["lockY"] = c.LockY;
				j["rotationOffset"] = Vec(c.RotationOffset);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const BillboardComponent d;
				auto& c = e.SetComponent<BillboardComponent>();
				c.LockY = j.value("lockY", d.LockY);
				c.RotationOffset = ReadVec3(j, "rotationOffset", d.RotationOffset);
			} });

		add({ "NavAgent",
			[](Entity e) { return e.HasComponent<NavAgentComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& a = e.GetComponent<NavAgentComponent>();
				j["speed"] = Num(a.Speed);
				j["stoppingDistance"] = Num(a.StoppingDistance);
				j["turnSpeed"] = Num(a.TurnSpeed);
				if (a.Follow) j["follow"] = std::to_string(a.Follow);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const NavAgentComponent d;
				auto& a = e.SetComponent<NavAgentComponent>();
				a.Speed = j.value("speed", d.Speed);
				a.StoppingDistance = j.value("stoppingDistance", d.StoppingDistance);
				a.TurnSpeed = j.value("turnSpeed", d.TurnSpeed);
				a.Follow = j.contains("follow") ? ParseId(j["follow"]) : 0;
				a.Dirty = a.Follow != 0;
			} });

		add({ "CharacterController",
			[](Entity e) { return e.HasComponent<CharacterControllerComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<CharacterControllerComponent>();
				j["radius"] = Num(c.Radius);
				j["height"] = Num(c.Height);
				j["offset"] = Vec(c.Offset);
				j["slopeLimit"] = Num(c.SlopeLimit);
				j["stepOffset"] = Num(c.StepOffset);
				j["pushStrength"] = Num(c.PushStrength);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const CharacterControllerComponent d;
				auto& c = e.SetComponent<CharacterControllerComponent>();
				c.Radius = j.value("radius", d.Radius);
				c.Height = j.value("height", d.Height);
				c.Offset = ReadVec3(j, "offset", d.Offset);
				c.SlopeLimit = j.value("slopeLimit", d.SlopeLimit);
				c.StepOffset = j.value("stepOffset", d.StepOffset);
				c.PushStrength = j.value("pushStrength", d.PushStrength);
			} });

		add({ "SphereCollider",
			[](Entity e) { return e.HasComponent<SphereColliderComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& c = e.GetComponent<SphereColliderComponent>();
				j["radius"] = Num(c.Radius);
				j["offset"] = Vec(c.Offset);
				if (c.IsTrigger) j["trigger"] = true;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const SphereColliderComponent defaults;
				auto& c = e.SetComponent<SphereColliderComponent>();
				c.Radius = j.value("radius", defaults.Radius);
				c.Offset = ReadVec3(j, "offset", glm::vec3(0.0f));
				c.IsTrigger = j.value("trigger", false);
			} });

		add({ "ReflectionProbe",
			[](Entity e) { return e.HasComponent<ReflectionProbeComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& p = e.GetComponent<ReflectionProbeComponent>();
				j["size"] = Vec(p.Size);
				j["blend"] = Num(p.BlendDistance);
				j["intensity"] = Num(p.Intensity);
				j["resolution"] = p.Resolution;
				if (!p.Baked.empty()) j["baked"] = p.Baked;
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				const ReflectionProbeComponent d;
				auto& p = e.SetComponent<ReflectionProbeComponent>();
				p.Size = ReadVec3(j, "size", d.Size);
				p.BlendDistance = j.value("blend", d.BlendDistance);
				p.Intensity = j.value("intensity", d.Intensity);
				p.Resolution = j.value("resolution", d.Resolution);
				p.Baked = j.value("baked", std::string());
			} });

		add({ "DirectionalLight",
			[](Entity e) { return e.HasComponent<DirectionalLightComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& l = e.GetComponent<DirectionalLightComponent>();
				j["color"] = Vec(l.Color);
				j["intensity"] = Num(l.Intensity);
				j["ambient"] = Num(l.Ambient);
				j["castShadows"] = l.CastShadows;
				j["shadowDistance"] = Num(l.ShadowDistance);
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& l = e.SetComponent<DirectionalLightComponent>();
				l.Color = ReadVec3(j, "color", glm::vec3(1.0f));
				l.Intensity = j.value("intensity", 1.0f);
				l.Ambient = j.value("ambient", 0.18f);
				l.CastShadows = j.value("castShadows", true);
				l.ShadowDistance = j.value("shadowDistance", 40.0f);
			} });

		add({ "Script",
			[](Entity e) { return e.HasComponent<ScriptComponent>(); },
			[](Entity e, Json& j)
			{
				const auto& script = e.GetComponent<ScriptComponent>();
				auto writeFields = [](const ScriptComponent::ValueMap& values) -> Json
				{
					// Sorted names: stable files.
					std::vector<std::string> names;
					for (const auto& [name, value] : values) names.push_back(name);
					std::sort(names.begin(), names.end());
					Json fields = Json::object();
					for (const std::string& name : names)
					{
						const ScriptValue& value = values.at(name);
						if (value.Type == ScriptValue::Kind::Entity) fields[name] = Json::object({ { "entity", std::to_string(value.Id) } });
						else if (value.Type == ScriptValue::Kind::Text) fields[name] = value.Text;
						else if (value.Type == ScriptValue::Kind::Bool) fields[name] = value.Data.x != 0.0f;
						else if (value.Type == ScriptValue::Kind::Vector) fields[name] = Vec(glm::vec3(value.Data));
						else fields[name] = Num(value.Data.x);
					}
					return fields;
				};
				j["class"] = script.ClassName;
				if (!script.Values.empty()) j["fields"] = writeFields(script.Values);
				if (!script.Extra.empty())
				{
					// More scripts on the same entity: { "class", "fields" } each.
					Json more = Json::array();
					for (const auto& slot : script.Extra)
					{
						Json item = { { "class", slot.ClassName } };
						if (!slot.Values.empty()) item["fields"] = writeFields(slot.Values);
						more.push_back(std::move(item));
					}
					j["more"] = std::move(more);
				}
			},
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				auto& script = e.SetComponent<ScriptComponent>(j.value("class", std::string()));
				auto readFields = [](const Json& fields, ScriptComponent::ValueMap& out)
				{
					for (auto it = fields.begin(); it != fields.end(); ++it)
					{
						ScriptValue value;
						if (it->is_object() && it->contains("entity")) { value.Type = ScriptValue::Kind::Entity; value.Id = ParseId((*it)["entity"]); }
						else if (it->is_string()) { value.Type = ScriptValue::Kind::Text; value.Text = it->get<std::string>(); }
						else if (it->is_boolean()) { value.Type = ScriptValue::Kind::Bool; value.Data.x = it->get<bool>() ? 1.0f : 0.0f; }
						else if (it->is_array() && it->size() >= 3) { value.Type = ScriptValue::Kind::Vector; value.Data = glm::vec4((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(), 0.0f); }
						else if (it->is_number()) { value.Type = ScriptValue::Kind::Number; value.Data.x = it->get<float>(); }
						else continue;
						out[it.key()] = value;
					}
				};
				readFields(j.value("fields", Json::object()), script.Values);
				for (const Json& item : j.value("more", Json::array()))
				{
					ScriptComponent::Slot slot;
					slot.ClassName = item.value("class", std::string());
					readFields(item.value("fields", Json::object()), slot.Values);
					script.Extra.push_back(std::move(slot));
				}
			} });

		add({ "PrefabInstance",
			[](Entity e) { return e.HasComponent<PrefabInstanceComponent>(); },
			[](Entity e, Json& j) { j["path"] = e.GetComponent<PrefabInstanceComponent>().Path; },
			[](Entity e, const Json& j, const SceneSerializerContext&)
			{
				e.SetComponent<PrefabInstanceComponent>(j.value("path", std::string()));
			} });
	});

	return handlers;
}

void SceneSerializer::Register(ComponentHandler handler)
{
	auto& handlers = Handlers();
	for (ComponentHandler& existing : handlers)
	{
		if (existing.Name == handler.Name)
		{
			existing = std::move(handler);   // re-registration replaces
			return;
		}
	}
	handlers.push_back(std::move(handler));
}

std::vector<std::string> SceneSerializer::GetRegisteredComponents()
{
	std::vector<std::string> names;
	for (const ComponentHandler& h : Handlers()) names.push_back(h.Name);
	return names;
}

// ------------------------------------------------------------------------------------------------
// Save
// ------------------------------------------------------------------------------------------------

Json SceneSerializer::Save(Scene& scene, const SceneSerializerContext& context)
{
	Json root;
	root["format"] = "TNgine.Scene";
	root["version"] = kFormatVersion;
	root["name"] = scene.GetName();

	const SceneEnvironment& environment = scene.GetEnvironment();
	root["environment"] = {
		{ "exposure", Num(environment.Exposure) },
		{ "autoExposure", environment.AutoExposure },
		{ "autoExposureMin", Num(environment.AutoExposureMin) },
		{ "autoExposureMax", Num(environment.AutoExposureMax) },
		{ "autoExposureSpeed", Num(environment.AutoExposureSpeed) },
		{ "toneMapping", ToString(environment.Tonemapper) },
		{ "antiAliasing", ToString(environment.Smoothing) },
		{ "bloom", environment.Bloom },
		{ "bloomIntensity", Num(environment.BloomIntensity) },
		{ "bloomThreshold", Num(environment.BloomThreshold) },
		{ "ambientOcclusion", environment.AmbientOcclusion },
		{ "occlusionRadius", Num(environment.OcclusionRadius) },
		{ "occlusionIntensity", Num(environment.OcclusionIntensity) },
		{ "sky", environment.Sky },
		{ "skyTop", Vec(environment.SkyTop) },
		{ "skyHorizon", Vec(environment.SkyHorizon) },
		{ "skyGround", Vec(environment.SkyGround) },
		{ "skyIntensity", Num(environment.SkyIntensity) },
		{ "skyImage", environment.SkyImage },
		{ "skyRotation", Num(environment.SkyRotation) },
		{ "reflectionIntensity", Num(environment.ReflectionIntensity) },
		{ "sceneReflections", environment.SceneReflections },
		{ "sceneReflectionDistance", Num(environment.SceneReflectionDistance) },
		{ "sun", environment.Sun },
		{ "sunSize", Num(environment.SunSize) },
		{ "sunIntensity", Num(environment.SunIntensity) },
		{ "fog", environment.Fog },
		{ "fogColor", Vec(environment.FogColor) },
		{ "fogDensity", Num(environment.FogDensity) },
		{ "fogStart", Num(environment.FogStart) },
		{ "temperature", Num(environment.Temperature) },
		{ "tint", Num(environment.Tint) },
		{ "contrast", Num(environment.Contrast) },
		{ "saturation", Num(environment.Saturation) },
		{ "vignette", Num(environment.Vignette) },
		{ "lut", environment.Lut },
		{ "lutStrength", Num(environment.LutStrength) },
		{ "reverbRoom", Num(environment.ReverbRoom) },
		{ "reverbDamping", Num(environment.ReverbDamping) },
		{ "echoDelay", Num(environment.EchoDelay) },
		{ "echoFeedback", Num(environment.EchoFeedback) },
		{ "equalizer", Json::array({ Num(environment.EqualizerLow), Num(environment.EqualizerMid), Num(environment.EqualizerHigh) }) },
	};

	Json entities = Json::array();
	for (Entity entity : scene.GetRootEntities())
	{
		WriteEntityTree(scene, entity, context, entities);
	}

	root["entities"] = std::move(entities);
	return root;
}

void SceneSerializer::WriteComponent(const ComponentHandler& handler, Entity entity, const SceneSerializerContext& context, Json& data)
{
	handler.Save(entity, data);

	// Asset references need the context (mesh library).
	if (handler.Name == "Foliage")
	{
		const auto& types = entity.GetComponent<FoliageComponent>().Types;
		for (size_t i = 0; i < types.size(); ++i)
		{
			const std::string mesh = (types[i].MeshAsset && context.Meshes) ? context.Meshes->FindName(types[i].MeshAsset) : std::string();
			const std::string texture = (types[i].Texture && context.Textures) ? context.Textures->FindName(types[i].Texture) : std::string();
			if (!mesh.empty()) data["types"][i]["mesh"] = mesh;
			if (!texture.empty()) data["types"][i]["texture"] = texture;
		}
	}
	if (handler.Name == "Terrain" && data.contains("layers"))
	{
		const auto& layers = entity.GetComponent<TerrainComponent>().Layers;
		for (size_t i = 0; i < layers.size(); ++i)
		{
			const std::string name = (layers[i].Texture && context.Textures) ? context.Textures->FindName(layers[i].Texture) : std::string();
			if (!name.empty()) data["layers"][i]["texture"] = name;
		}
	}
	if (handler.Name == "MeshRenderer")
	{
		const auto& mesh = entity.GetComponent<MeshRendererComponent>().MeshAsset;
		const std::string name = (mesh && context.Meshes) ? context.Meshes->FindName(mesh) : std::string();
		if (!name.empty()) data["mesh"] = name;
		else if (mesh && !entity.HasComponent<TerrainComponent>()) CLOG_WARN("[Scene] '{}': mesh not in the library, it will not be saved", entity.GetName());

		const auto& renderer = entity.GetComponent<MeshRendererComponent>();
		for (const MaterialTextureSlot& slot : kMaterialTextureSlots)
		{
			const Ref<RHITexture>& texture = renderer.*slot.Member;
			const std::string textureName = (texture && context.Textures) ? context.Textures->FindName(texture) : std::string();
			if (!textureName.empty()) data[slot.Key] = textureName;
			else if (texture) CLOG_WARN("[Scene] '{}': texture not in the library, it will not be saved", entity.GetName());
		}
	}
}

bool SceneSerializer::SaveComponent(Entity entity, const std::string& name, const SceneSerializerContext& context, Json& out)
{
	for (const ComponentHandler& handler : Handlers())
	{
		if (handler.Name != name) continue;
		if (!entity.IsValid() || !handler.Has(entity)) return false;
		out = Json::object();
		WriteComponent(handler, entity, context, out);
		return true;
	}
	return false;
}

bool SceneSerializer::LoadComponent(Entity entity, const std::string& name, const Json& data, const SceneSerializerContext& context)
{
	for (const ComponentHandler& handler : Handlers())
	{
		if (handler.Name != name || !entity.IsValid()) continue;
		try
		{
			handler.Load(entity, data, context);
			return true;
		}
		catch (const std::exception& e)
		{
			CLOG_ERROR("[Scene] cannot paste '{}': {}", name, e.what());
			return false;
		}
	}
	return false;
}

void SceneSerializer::WriteEntityTree(Scene& scene, Entity entity, const SceneSerializerContext& context, Json& out)
{
	// Depth first: parents always come before their children.
	Json e;
	e["id"] = std::to_string(entity.GetUUID());
	e["name"] = entity.GetName();
	if (!entity.GetComponent<TagComponent>().Active) e["active"] = false;   // written only when off
	if (Entity parent = entity.GetParent())
	{
		e["parent"] = std::to_string(parent.GetUUID());
	}

	Json components = Json::object();
	for (const ComponentHandler& handler : Handlers())
	{
		if (!handler.Has(entity)) continue;

		Json data = Json::object();
		WriteComponent(handler, entity, context, data);

		components[handler.Name] = std::move(data);
	}
	e["components"] = std::move(components);
	out.push_back(std::move(e));

	// Copy: a handler may not touch the hierarchy, but stay safe.
	const std::vector<entt::entity> children = entity.GetChildren();
	for (entt::entity child : children)
	{
		WriteEntityTree(scene, scene.Wrap(child), context, out);
	}
}

std::vector<Entity> SceneSerializer::CreateEntities(Scene& scene, const Json& entities, const SceneSerializerContext& context, bool keepIds)
{
	std::vector<Entity> created;
	std::unordered_map<uint64, Entity> byId;                    // id in the data -> new entity
	std::vector<std::pair<Entity, uint64>> parentLinks;

	for (const Json& e : entities)
	{
		Entity entity = scene.CreateEntity(e.value("name", std::string("Entity")));
		entity.GetComponent<TagComponent>().Active = e.value("active", true);
		created.push_back(entity);

		if (const uint64 id = e.contains("id") ? ParseId(e["id"]) : 0)
		{
			if (keepIds) entity.GetComponent<IDComponent>().ID = Core::UUID(id);
			byId[id] = entity;
		}
		if (e.contains("parent"))
		{
			parentLinks.emplace_back(entity, ParseId(e["parent"]));
		}

		const Json components = e.value("components", Json::object());
		for (auto it = components.begin(); it != components.end(); ++it)
		{
			auto handler = std::find_if(Handlers().begin(), Handlers().end(), [&](const ComponentHandler& h) { return h.Name == it.key(); });
			if (handler == Handlers().end())
			{
				CLOG_WARN("[Scene] '{}': unknown component '{}' skipped", entity.GetName(), it.key());
				continue;
			}
			handler->Load(entity, it.value(), context);
		}
	}

	// Hierarchy last: transforms in the data are already local to the parent.
	// A parent outside the set (duplicating a child) is linked by the caller.
	for (auto& [child, parentId] : parentLinks)
	{
		auto parent = byId.find(parentId);
		if (parent == byId.end())
		{
			if (keepIds) CLOG_WARN("[Scene] '{}': parent {} not found", child.GetName(), parentId);
			continue;
		}
		child.GetComponent<RelationshipComponent>().Parent = parent->second.GetHandle();
		parent->second.GetComponent<RelationshipComponent>().Children.push_back(child.GetHandle());
	}

	// New ids (duplicate, paste, prefab): a script field pointing at an entity of the set now
	// points at its copy (a door's reference to its own handle stays inside each copy).
	if (!keepIds)
	{
		auto remap = [&](uint64& id) { if (auto target = byId.find(id); target != byId.end()) id = target->second.GetUUID(); };
		for (Entity entity : created)
		{
			if (auto* joint = entity.TryGetComponent<JointComponent>(); joint && joint->Connected) remap(joint->Connected);
			if (auto* animator = entity.TryGetComponent<AnimatorComponent>()) 
			{
				for (uint64& id : animator->Nodes) remap(id);
				for (AnimatorIK& ik : animator->IK) if (ik.Target) remap(ik.Target);
			}
			if (auto* skin = entity.TryGetComponent<SkinnedMeshComponent>()) for (uint64& id : skin->Joints) remap(id);
			if (auto* agent = entity.TryGetComponent<NavAgentComponent>(); agent && agent->Follow) remap(agent->Follow);
			if (auto* follower = entity.TryGetComponent<SplineFollowerComponent>(); follower && follower->Spline) remap(follower->Spline);
			auto* script = entity.TryGetComponent<ScriptComponent>();
			if (!script) continue;
			for (size_t slot = 0; slot < script->Count(); ++slot)
			{
				for (auto& [name, value] : script->ValuesAt(slot))
				{
					if (value.Type != ScriptValue::Kind::Entity) continue;
					if (auto target = byId.find(value.Id); target != byId.end()) value.Id = target->second.GetUUID();
				}
			}
		}
	}

	return created;
}

Entity SceneSerializer::Duplicate(Scene& scene, Entity entity, const SceneSerializerContext& context)
{
	if (!entity.IsValid())
	{
		return {};
	}

	Json entities = Json::array();
	WriteEntityTree(scene, entity, context, entities);

	try
	{
		std::vector<Entity> created = CreateEntities(scene, entities, context, false);
		if (created.empty())
		{
			return {};
		}

		// Same parent as the original, so the same local transform lands at the same place.
		Entity copy = created.front();
		if (Entity parent = entity.GetParent())
		{
			copy.GetComponent<RelationshipComponent>().Parent = parent.GetHandle();
			parent.GetComponent<RelationshipComponent>().Children.push_back(copy.GetHandle());
		}
		scene.MoveEntity(copy, entity.GetParent(), scene.GetNextSibling(entity));   // right after the original
		return copy;
	}
	catch (const std::exception& e)
	{
		CLOG_ERROR("[Scene] cannot duplicate '{}': {}", entity.GetName(), e.what());
		return {};
	}
}

bool SceneSerializer::SaveToFile(Scene& scene, const std::filesystem::path& path, const SceneSerializerContext& context, std::string* error)
{
	const Json data = Save(scene, context);

	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);

	// Write next to the target then swap: a crash never leaves a half-written scene.
	const std::filesystem::path temp = path.string() + ".tmp";
	{
		std::ofstream file(temp, std::ios::binary | std::ios::trunc);
		if (!file)
		{
			if (error) *error = "cannot write " + temp.generic_string();
			return false;
		}
		std::string text;
		WritePretty(text, data, 0);
		file << text << '\n';
		if (!file)
		{
			if (error) *error = "write failed: " + temp.generic_string();
			return false;
		}
	}

	std::filesystem::rename(temp, path, ec);
	if (ec)
	{
		if (error) *error = "cannot replace " + path.generic_string() + ": " + ec.message();
		return false;
	}

	CLOG_INFO("[Scene] saved '{}' ({} entities) to {}", scene.GetName(), data["entities"].size(), path.generic_string());
	return true;
}

// ------------------------------------------------------------------------------------------------
// Load
// ------------------------------------------------------------------------------------------------

bool SceneSerializer::Load(Scene& scene, const Json& data, const SceneSerializerContext& context, std::string* error)
{
	try
	{
		if (data.value("format", std::string()) != "TNgine.Scene")
		{
			if (error) *error = "not a TNgine scene file";
			return false;
		}

		const int version = data.value("version", 0);
		if (version > kFormatVersion)
		{
			if (error) *error = "scene format v" + std::to_string(version) + " is newer than this engine (v" + std::to_string(kFormatVersion) + ")";
			return false;
		}

		scene.Clear();
		scene.SetName(data.value("name", std::string("Untitled")));

		// Optional: older scenes keep the defaults (Clear() reset them).
		const Json environmentData = data.value("environment", Json::object());
		SceneEnvironment& environment = scene.GetEnvironment();
		environment.Exposure = environmentData.value("exposure", environment.Exposure);
		environment.Tonemapper = ToneMappingFromString(environmentData.value("toneMapping", std::string()).c_str(), environment.Tonemapper);
		environment.Smoothing = AntiAliasingFromString(environmentData.value("antiAliasing", std::string()).c_str(), environment.Smoothing);
		environment.Bloom = environmentData.value("bloom", environment.Bloom);
		environment.BloomIntensity = environmentData.value("bloomIntensity", environment.BloomIntensity);
		environment.BloomThreshold = environmentData.value("bloomThreshold", environment.BloomThreshold);
		environment.AmbientOcclusion = environmentData.value("ambientOcclusion", environment.AmbientOcclusion);
		environment.OcclusionRadius = environmentData.value("occlusionRadius", environment.OcclusionRadius);
		environment.OcclusionIntensity = environmentData.value("occlusionIntensity", environment.OcclusionIntensity);
		environment.Sky = environmentData.value("sky", environment.Sky);
		environment.SkyTop = ReadVec3(environmentData, "skyTop", environment.SkyTop);
		environment.SkyHorizon = ReadVec3(environmentData, "skyHorizon", environment.SkyHorizon);
		environment.SkyGround = ReadVec3(environmentData, "skyGround", environment.SkyGround);
		environment.SkyIntensity = environmentData.value("skyIntensity", environment.SkyIntensity);
		environment.AutoExposure = environmentData.value("autoExposure", environment.AutoExposure);
		environment.AutoExposureMin = environmentData.value("autoExposureMin", environment.AutoExposureMin);
		environment.AutoExposureMax = environmentData.value("autoExposureMax", environment.AutoExposureMax);
		environment.AutoExposureSpeed = environmentData.value("autoExposureSpeed", environment.AutoExposureSpeed);
		environment.SkyImage = environmentData.value("skyImage", environment.SkyImage);
		environment.SkyRotation = environmentData.value("skyRotation", environment.SkyRotation);
		environment.ReflectionIntensity = environmentData.value("reflectionIntensity", environment.ReflectionIntensity);
		environment.SceneReflections = environmentData.value("sceneReflections", environment.SceneReflections);
		environment.SceneReflectionDistance = environmentData.value("sceneReflectionDistance", environment.SceneReflectionDistance);
		environment.Lut = environmentData.value("lut", environment.Lut);
		environment.LutStrength = environmentData.value("lutStrength", environment.LutStrength);
		environment.Sun = environmentData.value("sun", environment.Sun);
		environment.SunSize = environmentData.value("sunSize", environment.SunSize);
		environment.SunIntensity = environmentData.value("sunIntensity", environment.SunIntensity);
		environment.Fog = environmentData.value("fog", environment.Fog);
		environment.FogColor = ReadVec3(environmentData, "fogColor", environment.FogColor);
		environment.FogDensity = environmentData.value("fogDensity", environment.FogDensity);
		environment.FogStart = environmentData.value("fogStart", environment.FogStart);
		environment.Temperature = environmentData.value("temperature", environment.Temperature);
		environment.Tint = environmentData.value("tint", environment.Tint);
		environment.Contrast = environmentData.value("contrast", environment.Contrast);
		environment.Saturation = environmentData.value("saturation", environment.Saturation);
		environment.Vignette = environmentData.value("vignette", environment.Vignette);
		environment.ReverbRoom = environmentData.value("reverbRoom", environment.ReverbRoom);
		environment.ReverbDamping = environmentData.value("reverbDamping", environment.ReverbDamping);
		environment.EchoDelay = environmentData.value("echoDelay", environment.EchoDelay);
		environment.EchoFeedback = environmentData.value("echoFeedback", environment.EchoFeedback);
		if (environmentData.contains("equalizer") && environmentData["equalizer"].is_array() && environmentData["equalizer"].size() == 3)
		{
			environment.EqualizerLow = environmentData["equalizer"][0].get<float>();
			environment.EqualizerMid = environmentData["equalizer"][1].get<float>();
			environment.EqualizerHigh = environmentData["equalizer"][2].get<float>();
		}

		CreateEntities(scene, data.value("entities", Json::array()), context, true);
		return true;
	}
	catch (const std::exception& e)
	{
		if (error) *error = std::string("invalid scene data: ") + e.what();
		return false;
	}
}

bool SceneSerializer::LoadFromFile(Scene& scene, const std::filesystem::path& path, const SceneSerializerContext& context, std::string* error)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		if (error) *error = "cannot open " + path.generic_string();
		return false;
	}

	Json data;
	try
	{
		data = Json::parse(file, nullptr, true, true);   // allow comments in hand-edited files
	}
	catch (const std::exception& e)
	{
		if (error) *error = path.filename().generic_string() + ": " + e.what();
		return false;
	}

	if (!Load(scene, data, context, error))
	{
		return false;
	}

	CLOG_INFO("[Scene] loaded '{}' ({} entities) from {}", scene.GetName(), scene.GetEntityCount(), path.generic_string());
	return true;
}
