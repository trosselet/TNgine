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
//       float Speed = 1.0f;     // public: shown and edited in the editor's inspector
//       void OnUpdate(float dt) override { Transform().Rotation.y += Speed * dt; }
//   private:
//       TNGINE_FIELD() float m_Wobble = 0.0f;   // private, shown because of TNGINE_FIELD
//   };
//   TNGINE_SCRIPT(Rotator)
//
// and once per module:  TNGINE_SCRIPT_MODULE()
//
// Inspector fields: public float / int / bool / glm::vec3 / Entity / std::string members are shown automatically;
// private and protected ones with TNGINE_FIELD(); TNGINE_HIDE() hides a public one. Options:
//   TNGINE_FIELD(Range(0, 20))   a slider          TNGINE_FIELD(Speed(0.1f))   drag speed
//   TNGINE_FIELD(Color)          a colour picker (also any glm::vec3 whose name ends in Color)
// TNgineHeaderTool finds them in the sources at build time (also on live-coding rebuilds).

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include <Platform/Input/KeyCode.h>
#include <UI/Native/UIContext.h>
#include <Scene/Physics.h>
#include <Scene/Scene.h>

// Bumped whenever Script / IScriptHost change layout: the engine refuses mismatched modules.
#define TNGINE_SCRIPT_API_VERSION 39u   // 39: reflection probes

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

	class Script;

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

		// Sounds ("Audio://bounce.wav"): a voice id (0 when it cannot play), flat or at a 3D position.
		virtual uint32_t PlaySound(std::string_view path, float volume, bool spatial, const glm::vec3& position) = 0;
		virtual void StopSound(uint32_t voice) = 0;

		// Replaces the running scene at the end of the frame ("Level2", "Scenes://Menu.tscene";
		// empty: the current one again).
		virtual void LoadScene(std::string_view path) = 0;

		// Named controls (keyboard, mouse, gamepad), from the project's input settings.
		virtual bool ActionHeld(std::string_view action) = 0;
		virtual bool ActionDown(std::string_view action) = 0;
		virtual float Axis(std::string_view axis) = 0;

		// The running scripts of an entity, by index (nullptr past the last one).
		virtual Script* GetScriptAt(Entity entity, size_t index) = 0;

		// An entity's Audio Source played once more, with all its settings (3D, pitch, effects).
		virtual uint32_t PlayAudioSource(Entity entity, float volume) = 0;

		// The game paused (physics, animation, scripts' OnUpdate, sounds; OnGUI goes on), and quitting it.
		virtual void SetPaused(bool paused) = 0;
		virtual bool IsPaused() = 0;
		virtual void Quit() = 0;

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

	// Variables a script shows in the editor's inspector. Usually found in the sources (public
	// members, TNGINE_FIELD, see the top of this file); OnFields can add more by hand:
	//   void OnFields(ScriptFields& fields) override { fields.Float("Speed", m_Speed, 0.0f, 10.0f); }
	// Values set in edit mode are saved with the scene and given to every new instance;
	// in play mode the inspector edits the running instance.
	enum class ScriptFieldType : uint8_t { Float, Int, Bool, Vec3, Color, Entity, String };

	// The inspector label of a field: "JumpSpeed" -> "Jump Speed", "HDRColor" -> "HDR Color".
	inline std::string ScriptFieldLabel(std::string_view key)
	{
		auto isUpper = [](char c) { return c >= 'A' && c <= 'Z'; };
		auto isLower = [](char c) { return c >= 'a' && c <= 'z'; };
		auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
		std::string out;
		for (size_t i = 0; i < key.size(); ++i)
		{
			const char c = key[i];
			if (c == '_')
			{
				if (!out.empty() && out.back() != ' ') out += ' ';
				continue;
			}
			if (i > 0 && !out.empty() && out.back() != ' ')
			{
				const char prev = key[i - 1];
				const bool nextLower = i + 1 < key.size() && isLower(key[i + 1]);
				if ((isUpper(c) && (isLower(prev) || isDigit(prev))) || (isUpper(c) && isUpper(prev) && nextLower) || (isDigit(c) && !isDigit(prev))) out += ' ';
			}
			out += out.empty() && isLower(c) ? static_cast<char>(c - 'a' + 'A') : c;
		}
		return out;
	}

	struct ScriptField
	{
		std::string Name;
		ScriptFieldType Type = ScriptFieldType::Float;
		void* Value = nullptr;     // the script's member
		float Min = 0.0f;          // min >= max: unbounded
		float Max = 0.0f;
		float Speed = 0.01f;       // drag speed in the inspector
	};

	class ScriptFields
	{
	public:
		void Float(std::string name, float& value, float min = 0.0f, float max = 0.0f, float speed = 0.01f) { Add(std::move(name), ScriptFieldType::Float, &value, min, max, speed); }
		void Int(std::string name, int& value, int min = 0, int max = 0) { Add(std::move(name), ScriptFieldType::Int, &value, float(min), float(max), 0.1f); }
		void Bool(std::string name, bool& value) { Add(std::move(name), ScriptFieldType::Bool, &value, 0.0f, 0.0f, 0.0f); }
		void Vec3(std::string name, glm::vec3& value, float speed = 0.01f) { Add(std::move(name), ScriptFieldType::Vec3, &value, 0.0f, 0.0f, speed); }
		void Color(std::string name, glm::vec3& value) { Add(std::move(name), ScriptFieldType::Color, &value, 0.0f, 1.0f, 0.01f); }
		// Another entity of the scene, set by dragging it onto the field (invalid: none).
		void EntityRef(std::string name, ::TNgine::Entity& value) { Add(std::move(name), ScriptFieldType::Entity, &value, 0.0f, 0.0f, 0.0f); }
		// Text, e.g. an asset path: files dragged from the content browser fill it.
		void String(std::string name, std::string& value) { Add(std::move(name), ScriptFieldType::String, &value, 0.0f, 0.0f, 0.0f); }

		const std::vector<ScriptField>& Items() const { return m_Items; }

	private:
		void Add(std::string name, ScriptFieldType type, void* value, float min, float max, float speed)
		{
			ScriptField field;
			field.Name = std::move(name);
			field.Type = type;
			field.Value = value;
			field.Min = min;
			field.Max = max;
			field.Speed = speed;
			m_Items.push_back(std::move(field));
		}

		std::vector<ScriptField> m_Items;
	};

	namespace Detail
	{
		struct ScriptReflect;
	}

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

		// Variables added by hand to the ones found in the sources (see ScriptFields).
		virtual void OnFields(ScriptFields& /*fields*/) {}

		// Physics (Scene/Physics.h), after each physics step, before OnUpdate. `other` is the entity
		// touched; a trigger only reports OnTrigger*, without any collision response.
		virtual void OnCollisionEnter(Entity /*other*/) {}
		virtual void OnCollisionExit(Entity /*other*/) {}
		virtual void OnTriggerEnter(Entity /*other*/) {}
		virtual void OnTriggerExit(Entity /*other*/) {}

		// An event of a clip (AnimatorComponent::Events: a footstep...) played by this entity's animator,
		// or by one of its children's.
		virtual void OnAnimationEvent(const std::string& /*name*/) {}

		// The game's interface (score, health, hints, menus), drawn over the game view each frame while
		// playing, with the engine UI: ui.Text("Score: 3", 24.0f), ui.Button("Restart"), boxes...
		// Scripts draw one after the other, top to bottom.
		virtual void OnGUI(UI::Context& /*ui*/) {}

		// Every field: those found in the sources, then OnFields.
		void CollectFields(ScriptFields& fields)
		{
			if (m_GeneratedFields) m_GeneratedFields(*this, fields);
			OnFields(fields);
		}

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

		// Adds a script to an entity (next to the ones it already has).
		void AttachScript(Entity entity, std::string_view className) const
		{
			if (auto* scripts = entity.TryGetComponent<ScriptComponent>()) scripts->Add(std::string(className));
			else entity.AddComponent<ScriptComponent>(std::string(className));
		}

		// Removed at the end of the frame (with its children).
		void Destroy(Entity entity) const { GetScene().DestroyEntity(entity); }

		// ---- Other scripts ----
		// A script of an entity by its type (this entity by default), nullptr when it has none:
		//   if (auto* player = GetScript<Player>(other)) player->Hurt(10);
		template<typename T>
		T* GetScript(Entity entity = {}) const
		{
			if (!entity) entity = m_Entity;
			for (size_t i = 0;; ++i)
			{
				Script* script = m_Host->GetScriptAt(entity, i);
				if (!script) return nullptr;
				if (T* typed = dynamic_cast<T*>(script)) return typed;
			}
		}

		// ---- Sound ----
		// A one-shot heard everywhere (music, interface), or at a place in the world (3D).
		uint32_t PlaySound(std::string_view path, float volume = 1.0f) const { return m_Host->PlaySound(path, volume, false, glm::vec3(0.0f)); }
		uint32_t PlaySoundAt(std::string_view path, const glm::vec3& position, float volume = 1.0f) const { return m_Host->PlaySound(path, volume, true, position); }
		void StopSound(uint32_t voice) const { m_Host->StopSound(voice); }
		// This entity's (or another one's) Audio Source, once, where it stands, with its 3D
		// settings, pitch, low-pass and reverb; `volume` scales its own.
		uint32_t PlayAudioSource(float volume = 1.0f, Entity entity = {}) const { return m_Host->PlayAudioSource(entity ? entity : m_Entity, volume); }

		// ---- Scenes ----
		// Another level at the end of this frame: "Level2" means Scenes://Level2.tscene. Every
		// script of this scene stops (OnDestroy) and the new scene's start.
		void LoadScene(std::string_view path) const { m_Host->LoadScene(path); }
		// The current level from its start (a restart after a game over).
		void ReloadScene() const { m_Host->LoadScene({}); }
		// The game stands still (a pause menu): physics, animation, sounds and every OnUpdate. OnGUI
		// goes on, so a menu can resume it.
		void SetPaused(bool paused) const { m_Host->SetPaused(paused); }
		bool IsPaused() const { return m_Host->IsPaused(); }
		// The game ends (in the editor: play mode stops).
		void Quit() const { m_Host->Quit(); }

		// ---- Physics ----
		// The closest collider along a ray (this entity and its children are skipped).
		bool Raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, Physics::RaycastHit& hit) const
		{
			return Physics::Raycast(GetScene(), origin, direction, maxDistance, hit, false, m_Entity);
		}
		// Moves this entity's Character Controller by `motion` (velocity x dt) through the world;
		// then Get<CharacterControllerComponent>().Grounded says whether it stands on something.
		glm::vec3 Move(const glm::vec3& motion) const { return Physics::MoveCharacter(GetScene(), m_Entity, motion); }
		// Pushes this entity's dynamic rigidbody during the next physics step (newtons).
		void AddForce(const glm::vec3& force) const
		{
			if (auto* body = m_Entity.TryGetComponent<RigidbodyComponent>()) body->Force += force;
		}
		// Changes its velocity at once (m/s), whatever its mass: a jump, a hit.
		void AddImpulse(const glm::vec3& velocityChange) const
		{
			if (auto* body = m_Entity.TryGetComponent<RigidbodyComponent>()) body->Velocity += velocityChange;
		}

		// ---- Controls by name (keyboard, mouse, any gamepad: Xbox, PlayStation, ...) ----
		// "Jump", "Fire", "Restart" and the axes "Horizontal", "Vertical", "LookX", "LookY" by
		// default; the editor's Input window changes them.
		bool Action(std::string_view action) const { return m_Host->ActionHeld(action); }
		bool ActionDown(std::string_view action) const { return m_Host->ActionDown(action); }
		float Axis(std::string_view axis) const { return m_Host->Axis(axis); }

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
		friend struct Detail::ScriptReflect;

		Entity m_Entity;
		IScriptHost* m_Host = nullptr;
		void (*m_GeneratedFields)(Script&, ScriptFields&) = nullptr;   // set by the factory (TNGINE_SCRIPT)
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

		// Reaches the fields of a script (TNGINE_FIELD makes it a friend of the script class).
		struct ScriptReflect
		{
			// Defined for each script by TNGINE_SCRIPT, from the generated field list.
			template<typename T>
			static void Fields(Script& script, ScriptFields& fields);

			template<typename T>
			static Script* Create()
			{
				Script* script = new T();
				script->m_GeneratedFields = &Fields<T>;
				return script;
			}
		};
	}
}

// Shows a private / protected member in the inspector (and options for any member): put it right
// before the declaration. Read by TNgineHeaderTool; for the compiler it only grants access.
#define TNGINE_FIELD(...) friend struct ::TNgine::Detail::ScriptReflect;
// Keeps a public member out of the inspector.
#define TNGINE_HIDE(...)

// Registers a Script subclass under its class name (put it after the class, in a .cpp).
// TNGINE_GENERATED_FIELDS_<Class> comes from the header TNgineHeaderTool generates for the module.
#define TNGINE_SCRIPT(ClassName) \
	template<> void ::TNgine::Detail::ScriptReflect::Fields<ClassName>([[maybe_unused]] ::TNgine::Script& script, [[maybe_unused]] ::TNgine::ScriptFields& fields) \
	{ \
		[[maybe_unused]] ClassName& self = static_cast<ClassName&>(script); \
		TNGINE_GENERATED_FIELDS_##ClassName(self, fields) \
	} \
	static ::TNgine::Detail::ScriptAutoRegister s_TNgineScript_##ClassName(#ClassName, &::TNgine::Detail::ScriptReflect::Create<ClassName>);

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
