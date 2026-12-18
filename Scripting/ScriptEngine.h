#ifndef SCRIPT_ENGINE_H__INCLUDED
#define SCRIPT_ENGINE_H__INCLUDED

#include <chrono>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <Platform/OS/DynamicLibrary.h>
#include <ScriptAPI/Script.h>

namespace TNgine
{
	// Where the game's script module lives and how to rebuild it (filled by CMake, see
	// tngine_add_script_module). BuildCommand empty = no automatic recompilation.
	struct ScriptModuleDesc
	{
		std::string Name;              // target name, e.g. "SandboxScripts"
		std::string Directory;         // folder containing the built library
		std::string SourceDirectory;   // watched for edits (optional)
		std::string BuildCommand;      // e.g. cmake --build <dir> --target SandboxScripts --config Debug
		std::string BuildEnvironmentFile; // KEY=VALUE lines applied before building (MSVC + Ninja)
	};

	struct ScriptError
	{
		std::string Source;    // class name, "build" or "module"
		std::string Message;
	};

	// Engine services the script host needs (keeps this module free of Application).
	struct ScriptHostCallbacks
	{
		std::function<bool()> IsKeyboardBlocked;              // a UI text field has focus
		std::function<bool()> IsMouseBlocked;                 // the cursor is over a UI
		std::function<Ref<Mesh>(std::string_view)> GetMesh;   // "cube", "sphere", "plane", ...
		std::function<Entity(Scene&, std::string_view, const glm::vec3&)> InstantiatePrefab;   // "Prefabs://Crate.tprefab"
		std::function<uint32_t(std::string_view, float, bool, const glm::vec3&)> PlaySound;    // path, volume, spatial, position
		std::function<void(uint32_t)> StopSound;
		std::function<uint32_t(Entity, float)> PlayAudioSource;   // entity, volume scale
		std::function<void(std::string_view)> LoadScene;   // empty: reload the current one
		std::function<bool(std::string_view)> ActionHeld;
		std::function<bool(std::string_view)> ActionDown;
		std::function<float(std::string_view)> Axis;
		std::function<void(bool)> SetPaused;
		std::function<bool()> IsPaused;
		std::function<void()> Quit;
	};

	// Runs C++ scripts (TNgine::Script subclasses) from a hot-reloadable shared library.
	//
	// Live coding: save a script's .cpp while the game runs -> the module is rebuilt in the
	// background -> on success the library is swapped (OnSaveState / OnHotReload carry state),
	// on failure the compiler errors are reported and the previous code keeps running.
	class ScriptEngine
	{
	public:
		ScriptEngine();
		~ScriptEngine();

		ScriptEngine(const ScriptEngine&) = delete;
		ScriptEngine& operator=(const ScriptEngine&) = delete;

		void SetCallbacks(ScriptHostCallbacks callbacks) { m_Callbacks = std::move(callbacks); }
		const ScriptHostCallbacks& GetCallbacks() const { return m_Callbacks; }

		// Loads the module (and starts watching its sources when hot reload is enabled).
		bool LoadModule(const ScriptModuleDesc& desc);
		void SetHotReloadEnabled(bool enabled) { m_HotReload = enabled; }

		// Starts new scripts, applies a pending reload, calls OnUpdate, flushes destroyed entities.
		void Update(Scene& scene, float dt);

		// Live coding only (watch sources, build, swap the module), no script runs.
		// For frames where the simulation is stopped or paused (edit mode).
		void UpdateModule(Scene& scene);

		// Calls OnGUI on every running script (the editor's game view, a game's HUD layer).
		void DrawGUI(Scene& scene, UI::Context& ui);

		// Physics events to the scripts of both entities (OnCollisionEnter / Exit, OnTriggerEnter / Exit).
		void DispatchCollisions(Scene& scene, const std::vector<Physics::CollisionEvent>& events);
		// The events animators went by (AnimatorComponent::Fired), to the scripts of their entity and of its parents.
		void DispatchAnimationEvents(Scene& scene);

		// Calls OnDestroy on every running script of the scene and deletes them.
		void Stop(Scene& scene);

		// Rebuild + reload now (e.g. a "Reload scripts" button).
		void RequestRebuild();

		bool IsBuilding() const { return m_Build.valid(); }
		bool IsModuleLoaded() const { return m_Library.IsLoaded(); }
		uint32 GetModuleVersion() const { return m_ModuleVersion; }
		std::vector<std::string> GetScriptNames() const;

		// ---- Script files (live coding) ----
		// Where new scripts go (the watched source folder); empty: scripts cannot be created here.
		const std::string& GetSourceDirectory() const { return m_Desc.SourceDirectory; }
		// Writes <SourceDirectory>/<ClassName>.cpp from a template; the watcher then rebuilds and
		// reloads the module. False (with a reason) for a bad name, an existing class or file.
		bool CreateScript(const std::string& className, std::string* path = nullptr, std::string* error = nullptr);
		// The source file that registers the class (TNGINE_SCRIPT(ClassName)); empty when not found.
		std::string FindScriptSource(const std::string& className) const;
		// The new script's code.
		static std::string ScriptTemplate(const std::string& className);
		static bool IsValidClassName(const std::string& name);

		// A script class's fields with their default values (a temporary instance is created and
		// deleted). False when the class is unknown or the module is not loaded.
		struct FieldInfo
		{
			std::string Name;
			ScriptFieldType Type = ScriptFieldType::Float;
			glm::vec4 Default = glm::vec4(0.0f);
			std::string DefaultText;
			float Min = 0.0f, Max = 0.0f, Speed = 0.01f;
		};
		bool DescribeFields(const std::string& className, std::vector<FieldInfo>& out);
		// The running instance's fields (pointers into it: edit them live). False when not running.
		// slot: which of the entity's scripts (0: the first).
		bool GetLiveFields(Scene& scene, Entity entity, ScriptFields& out, size_t slot = 0);
		// Writes saved values into a script's fields (by name and type).
		// Entity fields are looked up in `scene` by UUID (none without a scene).
		static void ApplyValues(const ScriptFields& fields, const std::unordered_map<std::string, ScriptValue>& values, Scene* scene = nullptr);
		static std::unordered_map<std::string, ScriptValue> ReadValues(const ScriptFields& fields);
		static ScriptValue ReadValue(const ScriptField& field);
		static ScriptValue::Kind KindOf(ScriptFieldType type);
		size_t GetRunningScriptCount() const { return m_RunningScripts; }

		const std::deque<ScriptError>& GetErrors() const { return m_Errors; }
		void ClearErrors() { m_Errors.clear(); }

		// ---- Used by the host implementation ----
		Scene* GetCurrentScene() const { return m_CurrentScene; }
		float GetDeltaTime() const { return m_DeltaTime; }

	private:
		class Host;

		bool LoadLibraryCopy();
		void UnloadModule(Scene* scene, bool saveState);
		void Connect(Scene& scene);
		void ProcessFileChanges();
		void PollBuild();
		void StartBuild();
		void ReportError(const std::string& source, const std::string& message);
		Script* CreateInstance(const std::string& className);
		static void OnInstanceDestroyed(ScriptEngine& engine, entt::registry& registry, entt::entity handle);
		static void DestroyInstance(ScriptEngine& engine, Script*& instance, const std::string& className, bool failed);

	private:
		std::unique_ptr<Host> m_Host;
		ScriptHostCallbacks m_Callbacks;
		ScriptModuleDesc m_Desc;
		bool m_HotReload = true;

		Platform::DynamicLibrary m_Library;
		std::unordered_map<std::string, ScriptFactory> m_Factories;
		uint32 m_ModuleVersion = 0;
		uint32 m_CopyCounter = 0;
		std::string m_LoadedCopy;
		std::string m_LoadedPdbCopy;

		// Reload pipeline.
		bool m_ReloadRequested = false;
		uint32 m_ReloadAttempts = 0;
		std::unordered_map<uint64, ScriptState> m_SavedState;      // entity UUID + script slot -> state (hot reload)
		std::unordered_map<uint64, std::unordered_map<std::string, ScriptValue>> m_SavedFields;   // entity UUID + script slot -> field values (hot reload)
		std::future<std::pair<int, std::string>> m_Build;
		bool m_BuildQueued = false;
		bool m_SourcesDirty = false;
		bool m_LibraryChanged = false;
		std::chrono::steady_clock::time_point m_LastChange;
		uint64 m_WatcherSubscription = 0;

		Scene* m_CurrentScene = nullptr;
		Scene* m_ConnectedScene = nullptr;
		float m_DeltaTime = 0.0f;
		size_t m_RunningScripts = 0;

		std::deque<ScriptError> m_Errors;
	};
}

#endif // !SCRIPT_ENGINE_H__INCLUDED
