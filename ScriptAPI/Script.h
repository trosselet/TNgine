#ifndef TNGINE_SCRIPT_H__INCLUDED
#define TNGINE_SCRIPT_H__INCLUDED

// The only header a script module includes. Header-only on purpose: script modules
// are hot-reloadable shared libraries and must reach the engine's global state
// (input, log, ...) through IScriptHost, never through their own static copies.
//
//   #include <ScriptAPI/Script.h>
//   using namespace TNgine;
//
//   class Rotator : public Script
//   {
//   public:
//       float Speed = 1.0f;
//       void OnUpdate(float dt) override { Transform().Rotation.y += Speed * dt; }
//   };
//   TNGINE_SCRIPT(Rotator)
//
// and once per module:  TNGINE_SCRIPT_MODULE()

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include <Platform/Input/KeyCode.h>
#include <Scene/Scene.h>

// Bumped whenever Script / IScriptHost change layout: the engine refuses mismatched modules.
#define TNGINE_SCRIPT_API_VERSION 1u

#if defined(_WIN32)
	#define TNGINE_SCRIPT_EXPORT extern "C" __declspec(dllexport)
#else
	#define TNGINE_SCRIPT_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace TNgine
{
	enum class ScriptLogLevel
	{
		Info,
		Warning,
		Error
	};

	// Engine services available to scripts (implemented by the engine).
	class IScriptHost
	{
	public:
		virtual void Log(ScriptLogLevel level, std::string_view message) = 0;

		// Keyboard reads as released while a UI text field has focus;
		// mouse buttons / scroll while the cursor is over a UI.
		virtual bool KeyHeld(Key key) = 0;
		virtual bool KeyDown(Key key) = 0;
		virtual bool KeyReleased(Key key) = 0;
		virtual bool MouseHeld(MouseButton button) = 0;
		virtual bool MouseDown(MouseButton button) = 0;
		virtual glm::vec2 MousePosition() = 0;
		virtual glm::vec2 MouseDelta() = 0;
		virtual float Scroll() = 0;

		virtual float DeltaTime() = 0;
		virtual float Time() = 0;

		// Shared meshes: "cube", "sphere", "plane" (and whatever the game registers).
		virtual Ref<Mesh> GetMesh(std::string_view name) = 0;

		// A copy of a prefab ("Prefabs://Crate.tprefab"); invalid entity when it cannot be loaded.
		virtual Entity InstantiatePrefab(Scene& scene, std::string_view path, const glm::vec3& position) = 0;

	protected:
		~IScriptHost() = default;
	};

	// Values that survive a hot reload of the script module (see Script::OnSaveState).
	class ScriptState
	{
	public:
		void SetFloat(const std::string& key, float value) { m_Values[key] = glm::vec4(value, 0.0f, 0.0f, 0.0f); }
		void SetVec3(const std::string& key, const glm::vec3& value) { m_Values[key] = glm::vec4(value, 0.0f); }

		float GetFloat(const std::string& key, float fallback = 0.0f) const
		{
			auto it = m_Values.find(key);
			return it != m_Values.end() ? it->second.x : fallback;
		}

		glm::vec3 GetVec3(const std::string& key, const glm::vec3& fallback = glm::vec3(0.0f)) const
		{
			auto it = m_Values.find(key);
			return it != m_Values.end() ? glm::vec3(it->second) : fallback;
		}

		bool Has(const std::string& key) const { return m_Values.count(key) != 0; }
		bool Empty() const { return m_Values.empty(); }

	private:
		std::unordered_map<std::string, glm::vec4> m_Values;
	};

	// Base class of every C++ script. One instance per entity.
	class Script
	{
	public:
		virtual ~Script() = default;

		virtual void OnCreate() {}
		virtual void OnUpdate(float /*deltaTime*/) {}
		virtual void OnDestroy() {}

		// Hot reload: the old instance writes what must survive, the new one reads it.
		// By default nothing is kept and the new instance simply runs OnCreate().
		virtual void OnSaveState(ScriptState& /*state*/) {}
		virtual void OnHotReload(const ScriptState& /*state*/) { OnCreate(); }

	protected:
		// ---- Entity ----
		Entity Self() const { return m_Entity; }
		Scene& GetScene() const { return *m_Entity.GetScene(); }
		TransformComponent& Transform() const { return m_Entity.GetTransform(); }

		template<typename T> T& Get() const { return m_Entity.GetComponent<T>(); }
		template<typename T> T* TryGet() const { return m_Entity.TryGetComponent<T>(); }
		template<typename T> bool Has() const { return m_Entity.HasComponent<T>(); }

		// ---- World ----
		Entity Find(std::string_view name) const { return GetScene().FindEntityByName(name); }

		// Entity with a mesh renderer ("cube", "sphere", "plane").
		Entity Spawn(std::string_view mesh, const std::string& name, const glm::vec3& position = glm::vec3(0.0f)) const
		{
			Entity entity = GetScene().CreateEntity(name);
			entity.GetTransform().Position = position;
			entity.AddComponent<MeshRendererComponent>().MeshAsset = m_Host->GetMesh(mesh);
			return entity;
		}

		// A copy of a prefab made in the editor ("Prefabs://Crate.tprefab"), with its children,
		// components and scripts. Invalid entity when the prefab cannot be loaded (logged).
		Entity SpawnPrefab(std::string_view path, const glm::vec3& position = glm::vec3(0.0f)) const
		{
			return m_Host->InstantiatePrefab(GetScene(), path, position);
		}

		void AttachScript(Entity entity, std::string_view className) const { entity.SetComponent<ScriptComponent>(std::string(className)); }

		// Removed at the end of the frame (with its children).
		void Destroy(Entity entity) const { GetScene().DestroyEntity(entity); }

		// ---- Input / time ----
		bool KeyHeld(Key key) const { return m_Host->KeyHeld(key); }
		bool KeyDown(Key key) const { return m_Host->KeyDown(key); }
		bool KeyReleased(Key key) const { return m_Host->KeyReleased(key); }
		bool MouseHeld(MouseButton button) const { return m_Host->MouseHeld(button); }
		bool MouseDown(MouseButton button) const { return m_Host->MouseDown(button); }
		glm::vec2 MousePosition() const { return m_Host->MousePosition(); }
		glm::vec2 MouseDelta() const { return m_Host->MouseDelta(); }
		float Scroll() const { return m_Host->Scroll(); }
		float Time() const { return m_Host->Time(); }

		// ---- Log (std::format syntax) ----
		template<typename... Args>
		void Log(std::format_string<Args...> format, Args&&... args) const { m_Host->Log(ScriptLogLevel::Info, std::format(format, std::forward<Args>(args)...)); }

		template<typename... Args>
		void LogWarning(std::format_string<Args...> format, Args&&... args) const { m_Host->Log(ScriptLogLevel::Warning, std::format(format, std::forward<Args>(args)...)); }

		template<typename... Args>
		void LogError(std::format_string<Args...> format, Args&&... args) const { m_Host->Log(ScriptLogLevel::Error, std::format(format, std::forward<Args>(args)...)); }

		IScriptHost& Host() const { return *m_Host; }

	private:
		friend class ScriptEngine;

		Entity m_Entity;
		IScriptHost* m_Host = nullptr;
	};

	using ScriptFactory = Script* (*)();

	struct ScriptRegistration
	{
		const char* Name;
		ScriptFactory Create;
	};

	namespace Detail
	{
		// One list per binary (each module has its own copy of this function-local static).
		inline std::vector<ScriptRegistration>& ModuleScripts()
		{
			static std::vector<ScriptRegistration> scripts;
			return scripts;
		}

		struct ScriptAutoRegister
		{
			ScriptAutoRegister(const char* name, ScriptFactory create) { ModuleScripts().push_back({ name, create }); }
		};
	}
}

// Registers a Script subclass under its class name (put it after the class, in a .cpp).
#define TNGINE_SCRIPT(ClassName) \
	static ::TNgine::Detail::ScriptAutoRegister s_TNgineScript_##ClassName(#ClassName, []() -> ::TNgine::Script* { return new ClassName(); });

// Exactly once per script module: the entry points the engine looks up after loading it.
#define TNGINE_SCRIPT_MODULE() \
	TNGINE_SCRIPT_EXPORT uint32_t TNgine_ScriptApiVersion() { return TNGINE_SCRIPT_API_VERSION; } \
	TNGINE_SCRIPT_EXPORT const ::TNgine::ScriptRegistration* TNgine_GetScripts(uint32_t* count) \
	{ \
		auto& scripts = ::TNgine::Detail::ModuleScripts(); \
		*count = static_cast<uint32_t>(scripts.size()); \
		return scripts.data(); \
	}

#endif // !TNGINE_SCRIPT_H__INCLUDED
