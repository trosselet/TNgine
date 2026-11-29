// Lua API exposed to game scripts. Keep in sync with Content/Assets/Scripts/README.md.

#include "LuaCommon.h"

#include <cstdio>
#include <optional>

#include <glm/gtx/norm.hpp>

#include <Core/Utils/Utils.hpp>
#include <Platform/Input/Input.h>

namespace TNgine
{
	namespace
	{
		std::string Concat(sol::variadic_args args, sol::state_view lua)
		{
			std::string out;
			sol::protected_function tostring = lua["tostring"];
			bool first = true;
			for (auto arg : args)
			{
				if (!first) out += ' ';
				first = false;
				sol::protected_function_result r = tostring(arg);
				out += r.valid() ? r.get<std::string>() : std::string("?");
			}
			return out;
		}

		std::string Vec3ToString(const glm::vec3& v)
		{
			char buffer[96];
			std::snprintf(buffer, sizeof(buffer), "Vec3(%.3f, %.3f, %.3f)", v.x, v.y, v.z);
			return buffer;
		}

		void RegisterMath(sol::state& lua)
		{
			lua.new_usertype<glm::vec3>("Vec3",
				sol::call_constructor, sol::factories(
					[]() { return glm::vec3(0.0f); },
					[](float v) { return glm::vec3(v); },
					[](float x, float y, float z) { return glm::vec3(x, y, z); }),
				"x", &glm::vec3::x,
				"y", &glm::vec3::y,
				"z", &glm::vec3::z,
				sol::meta_function::addition, [](const glm::vec3& a, const glm::vec3& b) { return a + b; },
				sol::meta_function::subtraction, [](const glm::vec3& a, const glm::vec3& b) { return a - b; },
				sol::meta_function::multiplication, sol::overload(
					[](const glm::vec3& a, float s) { return a * s; },
					[](float s, const glm::vec3& a) { return a * s; },
					[](const glm::vec3& a, const glm::vec3& b) { return a * b; }),
				sol::meta_function::division, [](const glm::vec3& a, float s) { return a / s; },
				sol::meta_function::unary_minus, [](const glm::vec3& a) { return -a; },
				sol::meta_function::equal_to, [](const glm::vec3& a, const glm::vec3& b) { return a == b; },
				sol::meta_function::to_string, &Vec3ToString,
				"length", [](const glm::vec3& v) { return glm::length(v); },
				"length_squared", [](const glm::vec3& v) { return glm::length2(v); },
				"normalized", [](const glm::vec3& v) { const float l = glm::length(v); return l > 1e-6f ? v / l : glm::vec3(0.0f); },
				"copy", [](const glm::vec3& v) { return v; },
				"set", [](glm::vec3& v, float x, float y, float z) { v = { x, y, z }; },
				"dot", [](const glm::vec3& a, const glm::vec3& b) { return glm::dot(a, b); },
				"cross", [](const glm::vec3& a, const glm::vec3& b) { return glm::cross(a, b); },
				"distance", [](const glm::vec3& a, const glm::vec3& b) { return glm::distance(a, b); },
				"lerp", [](const glm::vec3& a, const glm::vec3& b, float t) { return glm::mix(a, b, t); });

			// A few helpers missing from Lua's math library.
			sol::table math = lua["math"];
			math["clamp"] = [](float v, float lo, float hi) { return std::clamp(v, lo, hi); };
			math["lerp"] = [](float a, float b, float t) { return a + (b - a) * t; };
			math["sign"] = [](float v) { return (v > 0.0f) - (v < 0.0f); };
		}

		void RegisterScene(sol::state& lua, ScriptEngine& engine)
		{
			lua.new_usertype<TransformComponent>("Transform", sol::no_constructor,
				"position", &TransformComponent::Position,
				"rotation", &TransformComponent::Rotation,   // Euler radians
				"scale", &TransformComponent::Scale,
				"forward", &TransformComponent::Forward,
				"right", &TransformComponent::Right,
				"up", &TransformComponent::Up);

			lua.new_usertype<Entity>("Entity", sol::no_constructor,
				"valid", &Entity::IsValid,
				"name", sol::property(
					[](const Entity& e) { return e.IsValid() ? e.GetName() : std::string(); },
					[](Entity& e, const std::string& name) { if (e.IsValid()) e.GetComponent<TagComponent>().Name = name; }),
				// nil once the entity is destroyed.
				"transform", sol::property([](const Entity& e) { return e.TryGetComponent<TransformComponent>(); }),
				"world_position", [](const Entity& e) { return e.IsValid() ? e.GetScene()->GetWorldPosition(e) : glm::vec3(0.0f); },
				"parent", sol::property([](const Entity& e) -> std::optional<Entity>
				{
					Entity parent = e.GetParent();
					return parent.IsValid() ? std::optional<Entity>(parent) : std::nullopt;
				}),
				"set_parent", [](Entity& e, sol::optional<Entity> parent) { if (e.IsValid()) e.SetParent(parent ? *parent : Entity()); },
				"children", [](const Entity& e)
				{
					std::vector<Entity> out;
					if (e.IsValid())
					{
						for (entt::entity child : e.GetChildren()) out.emplace_back(child, e.GetScene());
					}
					return sol::as_table(out);
				},
				"destroy", [](Entity& e) { if (e.IsValid()) e.GetScene()->DestroyEntity(e); },
				"set_color", [](Entity& e, float r, float g, float b, sol::optional<float> a)
				{
					if (auto* mesh = e.TryGetComponent<MeshRendererComponent>()) mesh->Color = { r, g, b, a.value_or(mesh->Color.a) };
				},
				"get_color", [](const Entity& e) -> std::tuple<float, float, float, float>
				{
					if (auto* mesh = e.TryGetComponent<MeshRendererComponent>()) return { mesh->Color.r, mesh->Color.g, mesh->Color.b, mesh->Color.a };
					return { 1.0f, 1.0f, 1.0f, 1.0f };
				},
				"set_script", [](Entity& e, const std::string& path) { if (e.IsValid()) e.SetComponent<ScriptComponent>(path); },
				"uuid", [](const Entity& e) { return e.IsValid() ? std::to_string(e.GetUUID()) : std::string(); },
				sol::meta_function::equal_to, [](const Entity& a, const Entity& b) { return a == b; },
				sol::meta_function::to_string, [](const Entity& e) { return e.IsValid() ? "Entity(" + e.GetName() + ")" : std::string("Entity(destroyed)"); });

			sol::table scene = lua.create_named_table("Scene");

			scene["find"] = [&engine](const std::string& name) -> std::optional<Entity>
			{
				Scene* s = engine.GetCurrentScene();
				if (!s) return std::nullopt;
				Entity e = s->FindEntityByName(name);
				return e.IsValid() ? std::optional<Entity>(e) : std::nullopt;
			};

			scene["create"] = [&engine](const std::string& name, sol::optional<Entity> parent) -> std::optional<Entity>
			{
				Scene* s = engine.GetCurrentScene();
				if (!s) return std::nullopt;
				return s->CreateEntity(name, parent ? *parent : Entity());
			};

			// Scene.spawn("cube", "Name", position?) -> entity with a mesh renderer.
			scene["spawn"] = [&engine](const std::string& mesh, sol::optional<std::string> name, sol::optional<glm::vec3> position) -> std::optional<Entity>
			{
				Scene* s = engine.GetCurrentScene();
				if (!s) return std::nullopt;

				Ref<Mesh> asset = engine.GetHost().GetMesh ? engine.GetHost().GetMesh(mesh) : nullptr;
				if (!asset)
				{
					throw std::runtime_error("unknown mesh '" + mesh + "' (cube, sphere, plane)");
				}

				Entity e = s->CreateEntity(name.value_or(mesh));
				e.AddComponent<MeshRendererComponent>().MeshAsset = asset;
				if (position) e.GetTransform().Position = *position;
				return e;
			};

			scene["count"] = [&engine]() { return engine.GetCurrentScene() ? engine.GetCurrentScene()->GetEntityCount() : size_t(0); };

			sol::table time = lua.create_named_table("Time");
			time["delta"] = [&engine]() { return engine.GetDeltaTime(); };
			time["elapsed"] = [&engine]() { return engine.GetCurrentScene() ? engine.GetCurrentScene()->GetTime() : 0.0f; };
		}

		void RegisterInput(sol::state& lua, ScriptEngine& engine)
		{
			sol::table keys = lua.create_named_table("Key");
			for (char c = 'A'; c <= 'Z'; ++c)
			{
				keys[std::string(1, c)] = static_cast<int>(c);
			}
			for (int d = 0; d <= 9; ++d)
			{
				keys["D" + std::to_string(d)] = static_cast<int>(Key::D0) + d;
			}
			for (int f = 1; f <= 12; ++f)
			{
				keys["F" + std::to_string(f)] = static_cast<int>(Key::F1) + f - 1;
			}
			keys["Space"] = static_cast<int>(Key::Space);
			keys["Escape"] = static_cast<int>(Key::Escape);
			keys["Enter"] = static_cast<int>(Key::Enter);
			keys["Tab"] = static_cast<int>(Key::Tab);
			keys["Backspace"] = static_cast<int>(Key::Backspace);
			keys["Left"] = static_cast<int>(Key::Left);
			keys["Right"] = static_cast<int>(Key::Right);
			keys["Up"] = static_cast<int>(Key::Up);
			keys["Down"] = static_cast<int>(Key::Down);
			keys["LeftShift"] = static_cast<int>(Key::LeftShift);
			keys["LeftControl"] = static_cast<int>(Key::LeftControl);
			keys["LeftAlt"] = static_cast<int>(Key::LeftAlt);

			auto keyboardBlocked = [&engine]() { return engine.GetHost().IsKeyboardBlocked && engine.GetHost().IsKeyboardBlocked(); };
			auto mouseBlocked = [&engine]() { return engine.GetHost().IsMouseBlocked && engine.GetHost().IsMouseBlocked(); };

			sol::table input = lua.create_named_table("Input");
			// Keyboard is ignored while a UI text field has focus.
			input["key_held"] = [keyboardBlocked](int key) { return !keyboardBlocked() && Input::IsKeyPressed(static_cast<Key>(key)); };
			input["key_down"] = [keyboardBlocked](int key) { return !keyboardBlocked() && Input::IsKeyDown(static_cast<Key>(key)); };
			input["key_released"] = [keyboardBlocked](int key) { return !keyboardBlocked() && Input::IsKeyReleased(static_cast<Key>(key)); };
			// Mouse buttons are ignored over a UI. 0 = left, 1 = right, 2 = middle.
			input["mouse_held"] = [mouseBlocked](int b) { return !mouseBlocked() && Input::IsMouseButtonPressed(static_cast<MouseButton>(b)); };
			input["mouse_down"] = [mouseBlocked](int b) { return !mouseBlocked() && Input::IsMouseButtonDown(static_cast<MouseButton>(b)); };
			input["mouse_position"] = []() { return std::make_tuple(Input::GetMouseX(), Input::GetMouseY()); };
			input["mouse_delta"] = []() { return std::make_tuple(Input::GetMouseDeltaX(), Input::GetMouseDeltaY()); };
			input["scroll"] = [mouseBlocked]() { return mouseBlocked() ? 0.0f : Input::GetScrollDelta(); };
		}

		void RegisterLog(sol::state& lua)
		{
			sol::table log = lua.create_named_table("Log");
			log["info"] = [](sol::variadic_args args, sol::this_state s) { CLOG_INFO("[Lua] {}", Concat(args, s)); };
			log["warn"] = [](sol::variadic_args args, sol::this_state s) { CLOG_WARN("[Lua] {}", Concat(args, s)); };
			log["error"] = [](sol::variadic_args args, sol::this_state s) { CLOG_ERROR("[Lua] {}", Concat(args, s)); };

			// print() goes to the engine log too.
			lua["print"] = [](sol::variadic_args args, sol::this_state s) { CLOG_INFO("[Lua] {}", Concat(args, s)); };
		}
	}

	void RegisterLuaBindings(sol::state& lua, ScriptEngine& engine)
	{
		RegisterMath(lua);
		RegisterScene(lua, engine);
		RegisterInput(lua, engine);
		RegisterLog(lua);
	}
}
