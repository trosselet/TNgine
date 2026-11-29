#ifndef SCRIPT_ENGINE_H__INCLUDED
#define SCRIPT_ENGINE_H__INCLUDED

#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <Scene/Scene.h>

namespace TNgine
{
	struct ScriptError
	{
		std::string Path;
		std::string Message;
	};

	// Hooks the engine provides to scripts (keeps this module free of Application).
	struct ScriptHost
	{
		std::function<bool()> IsKeyboardBlocked;           // a UI text field has focus
		std::function<bool()> IsMouseBlocked;              // the mouse is over a UI
		std::function<Ref<Mesh>(const std::string&)> GetMesh; // "cube", "sphere", "plane", ...
	};

	// Runs Lua scripts attached to entities (ScriptComponent).
	//
	// A script is a .lua file defining any of:
	//   function OnCreate(self)        -- once, when the entity's script starts
	//   function OnUpdate(self, dt)    -- every frame
	//   function OnDestroy(self)       -- entity destroyed or script removed
	//   function OnReload(self)        -- after a hot reload (variables are kept)
	//
	// Each entity runs its own copy (own variables). Editing the file while the game
	// runs reloads it on every entity using it; a script error is logged and only
	// that script stops until the file is fixed.
	class ScriptEngine
	{
	public:
		ScriptEngine();
		~ScriptEngine();

		ScriptEngine(const ScriptEngine&) = delete;
		ScriptEngine& operator=(const ScriptEngine&) = delete;

		void SetHost(ScriptHost host) { m_Host = std::move(host); }
		const ScriptHost& GetHost() const { return m_Host; }

		void SetHotReloadEnabled(bool enabled) { m_HotReload = enabled; }

		// Starts new scripts, applies reloads, calls OnUpdate, then flushes destroyed entities.
		void Update(Scene& scene, float dt);

		// Calls OnDestroy on every running script of the scene and releases them.
		void Stop(Scene& scene);

		// Runs a Lua snippet in the global environment (console / debugging).
		bool Execute(const std::string& code, std::string* error = nullptr);

		// Most recent errors (newest first) for UI display.
		const std::deque<ScriptError>& GetErrors() const { return m_Errors; }
		void ClearErrors() { m_Errors.clear(); }

		size_t GetRunningScriptCount() const { return m_RunningScripts; }

		// ---- Used by the bindings ----
		Scene* GetCurrentScene() const { return m_CurrentScene; }
		float GetDeltaTime() const { return m_DeltaTime; }
		void ReportError(const std::string& path, const std::string& message);

	private:
		struct Impl;

		void Connect(Scene& scene);
		static void OnInstanceDestroyed(ScriptEngine& engine, entt::registry& registry, entt::entity handle);
		void OnFileChanged(const std::string& diskPath);
		void ProcessReloads();
		std::string MakeKey(const std::string& path) const;

	private:
		std::unique_ptr<Impl> m_Impl;
		ScriptHost m_Host;
		bool m_HotReload = true;

		Scene* m_CurrentScene = nullptr;
		Scene* m_ConnectedScene = nullptr;
		float m_DeltaTime = 0.0f;
		size_t m_RunningScripts = 0;

		// Hot reload bookkeeping.
		uint64 m_WatcherSubscription = 0;
		std::unordered_map<std::string, std::string> m_WatchedFiles;   // disk key -> virtual path
		std::unordered_map<std::string, uint32> m_Versions;            // virtual path -> version
		std::unordered_set<std::string> m_DirtyFiles;
		std::chrono::steady_clock::time_point m_LastChange;

		std::deque<ScriptError> m_Errors;
	};
}

#endif // !SCRIPT_ENGINE_H__INCLUDED
