#include "LuaCommon.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include <Core/Utils/Utils.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>
#include <Platform/FileWatcher/FileWatcher.h>

using namespace TNgine;

namespace
{
	constexpr auto kReloadDebounce = std::chrono::milliseconds(120);
	constexpr size_t kMaxErrors = 32;

	// Snapshot of a script's variables (not functions) right after its file ran.
	sol::table SnapshotVariables(sol::state& lua, const sol::environment& env)
	{
		sol::table snapshot = lua.create_table();
		for (const auto& [key, value] : env)
		{
			if (value.get_type() != sol::type::function)
			{
				snapshot[key] = value;
			}
		}
		return snapshot;
	}

	// Hot reload: a variable the script changed at runtime keeps its live value;
	// one still at its initial value takes the (possibly edited) value from the new file.
	void CarryOverState(const sol::environment& oldEnv, const sol::table& oldInitial, sol::environment& newEnv)
	{
		for (const auto& [key, value] : oldEnv)
		{
			if (value.get_type() == sol::type::function)
			{
				continue;
			}

			const sol::object initial = oldInitial.valid() ? oldInitial[key] : sol::object();
			const bool modifiedAtRuntime = !initial.valid() || initial.get_type() == sol::type::lua_nil || initial != value;

			if (modifiedAtRuntime)
			{
				newEnv[key] = value;
			}
		}
	}
}

ScriptEngine::ScriptEngine() : m_Impl(std::make_unique<Impl>())
{
	sol::state& lua = m_Impl->Lua;
	lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table, sol::lib::coroutine, sol::lib::utf8, sol::lib::os);

	RegisterLuaBindings(lua, *this);

	m_WatcherSubscription = FileSystem::FileWatcher::Instance().Subscribe([this](const FileSystem::FileChangeEvent& e)
	{
		if (e.Action != FileSystem::FileAction::Removed)
		{
			OnFileChanged(e.FilePath.String());
		}
	});

	CLOG_INFO("[Script] {} ready", LUA_RELEASE);
}

ScriptEngine::~ScriptEngine()
{
	FileSystem::FileWatcher::Instance().Unsubscribe(m_WatcherSubscription);

	// Script instances hold Lua references: release them while the state is alive.
	// (If the scene died first, its shutdown listener already did this and reset m_ConnectedScene.)
	if (m_ConnectedScene)
	{
		Scene* scene = m_ConnectedScene;
		Stop(*scene);
		scene->GetRegistry().on_destroy<ScriptInstanceComponent>().disconnect(this);
		scene->RemoveShutdownListener(this);
		m_ConnectedScene = nullptr;
	}
}

std::string ScriptEngine::MakeKey(const std::string& path) const
{
	std::string key = std::filesystem::path(path).lexically_normal().generic_string();
#if defined(TNGINE_OS_WINDOWS) || defined(TNGINE_OS_MAC)
	std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
	return key;
}

void ScriptEngine::ReportError(const std::string& path, const std::string& message)
{
	CLOG_ERROR("[Script] {}: {}", path, message);
	m_Errors.push_front({ path, message });
	if (m_Errors.size() > kMaxErrors)
	{
		m_Errors.pop_back();
	}
}

void ScriptEngine::Connect(Scene& scene)
{
	if (m_ConnectedScene == &scene)
	{
		return;
	}

	if (m_ConnectedScene)
	{
		m_ConnectedScene->GetRegistry().on_destroy<ScriptInstanceComponent>().disconnect(this);
		m_ConnectedScene->RemoveShutdownListener(this);
	}

	// The scene is being destroyed: stop its scripts now (OnDestroy runs with the world intact).
	scene.AddShutdownListener(this, [this, &scene]()
	{
		m_CurrentScene = &scene;
		scene.GetRegistry().clear<ScriptInstanceComponent>();
		scene.GetRegistry().on_destroy<ScriptInstanceComponent>().disconnect(this);
		if (m_ConnectedScene == &scene) m_ConnectedScene = nullptr;
		if (m_CurrentScene == &scene) m_CurrentScene = nullptr;
	});

	// OnDestroy runs while the entity (and its components) still exist.
	scene.GetRegistry().on_destroy<ScriptInstanceComponent>().connect<&ScriptEngine::OnInstanceDestroyed>(*this);
	m_ConnectedScene = &scene;
}

void ScriptEngine::OnInstanceDestroyed(ScriptEngine& engine, entt::registry& registry, entt::entity handle)
{
	ScriptInstanceComponent& instance = registry.get<ScriptInstanceComponent>(handle);
	if (!instance.Failed && instance.OnDestroy.valid() && engine.m_CurrentScene)
	{
		sol::protected_function_result result = instance.OnDestroy(engine.m_CurrentScene->Wrap(handle));
		if (!result.valid())
		{
			sol::error error = result;
			engine.ReportError(instance.Path, error.what());
		}
	}
}

void ScriptEngine::OnFileChanged(const std::string& diskPath)
{
	if (!m_HotReload)
	{
		return;
	}

	const std::string key = MakeKey(diskPath);
	if (m_WatchedFiles.count(key))
	{
		m_DirtyFiles.insert(key);
		m_LastChange = std::chrono::steady_clock::now();
	}
}

void ScriptEngine::ProcessReloads()
{
	if (m_DirtyFiles.empty() || std::chrono::steady_clock::now() - m_LastChange < kReloadDebounce)
	{
		return;
	}

	for (const std::string& key : m_DirtyFiles)
	{
		const std::string& path = m_WatchedFiles[key];
		++m_Versions[path];
		CLOG_INFO("[Script] {} changed, reloading", path);
	}
	m_DirtyFiles.clear();
}

void ScriptEngine::Update(Scene& scene, float dt)
{
	Connect(scene);
	m_CurrentScene = &scene;
	m_DeltaTime = dt;
	scene.AdvanceTime(dt);

	ProcessReloads();

	sol::state& lua = m_Impl->Lua;
	entt::registry& registry = scene.GetRegistry();

	// Snapshot: scripts may create entities (and scripts) while we iterate.
	std::vector<entt::entity> scripted;
	for (auto [handle, script] : registry.view<ScriptComponent>().each())
	{
		scripted.push_back(handle);
	}

	auto load = [&](const std::string& path, ScriptInstanceComponent& instance, Entity self, bool reload) -> bool
	{
		std::string source;
		if (!FileSystem::VirtualFileSystem::Instance().ReadText(path, source))
		{
			ReportError(path, "script file not found");
			return false;
		}

		// Watch the file on disk for hot reload.
		if (auto disk = FileSystem::VirtualFileSystem::Instance().ResolveDiskPath(path))
		{
			m_WatchedFiles[MakeKey(disk->String())] = path;
		}

		sol::environment env(lua, sol::create, lua.globals());
		sol::load_result chunk = lua.load(source, "@" + path);
		if (!chunk.valid())
		{
			sol::error error = chunk;
			ReportError(path, error.what());
			return false;
		}

		sol::protected_function body = chunk;
		sol::set_environment(env, body);
		sol::protected_function_result ran = body();
		if (!ran.valid())
		{
			sol::error error = ran;
			ReportError(path, error.what());
			return false;
		}

		sol::table initial = SnapshotVariables(lua, env);

		if (reload && instance.Env.valid())
		{
			CarryOverState(instance.Env, instance.InitialValues, env);
		}

		instance.Env = env;
		instance.InitialValues = initial;
		instance.OnUpdate = env["OnUpdate"];
		instance.OnDestroy = env["OnDestroy"];
		instance.Failed = false;

		sol::protected_function start = reload ? env["OnReload"] : env["OnCreate"];
		if (start.valid())
		{
			sol::protected_function_result result = start(self);
			if (!result.valid())
			{
				sol::error error = result;
				ReportError(path, error.what());
				instance.Failed = true;
			}
		}
		return true;
	};

	size_t running = 0;

	for (entt::entity handle : scripted)
	{
		if (!registry.valid(handle) || !registry.all_of<ScriptComponent>(handle))
		{
			continue;
		}

		Entity self = scene.Wrap(handle);
		const std::string path = registry.get<ScriptComponent>(handle).Path;
		const uint32 version = m_Versions[path];

		ScriptInstanceComponent* instance = registry.try_get<ScriptInstanceComponent>(handle);

		if (!instance || instance->Path != path)
		{
			if (instance)
			{
				registry.remove<ScriptInstanceComponent>(handle); // runs OnDestroy of the old script
			}
			ScriptInstanceComponent& created = registry.emplace<ScriptInstanceComponent>(handle);
			created.Path = path;
			created.Version = version;
			if (!load(path, created, self, false))
			{
				created.Failed = true;
			}
			instance = registry.try_get<ScriptInstanceComponent>(handle);
		}
		else if (instance->Version != version)
		{
			instance->Version = version;
			if (load(path, *instance, self, true))
			{
				CLOG_INFO("[Script] {} reloaded on '{}'", path, self.GetName());
			}
			else
			{
				instance->Failed = true;
			}
		}

		if (!instance || instance->Failed)
		{
			continue;
		}

		++running;

		if (instance->OnUpdate.valid())
		{
			sol::protected_function_result result = instance->OnUpdate(self, dt);
			if (!result.valid())
			{
				sol::error error = result;
				ReportError(path, error.what());
				// Re-fetch: the script may have destroyed / changed components.
				if (ScriptInstanceComponent* current = registry.try_get<ScriptInstanceComponent>(handle))
				{
					current->Failed = true;
				}
			}
		}
	}

	// Script removed from an entity: stop it.
	std::vector<entt::entity> orphans;
	for (auto [handle, instance] : registry.view<ScriptInstanceComponent>().each())
	{
		if (!registry.all_of<ScriptComponent>(handle))
		{
			orphans.push_back(handle);
		}
	}
	for (entt::entity handle : orphans)
	{
		registry.remove<ScriptInstanceComponent>(handle);
	}

	m_RunningScripts = running;

	scene.FlushDestroyed();
}

void ScriptEngine::Stop(Scene& scene)
{
	m_CurrentScene = &scene;
	Connect(scene);
	scene.GetRegistry().clear<ScriptInstanceComponent>(); // OnDestroy for each
	m_RunningScripts = 0;
}

bool ScriptEngine::Execute(const std::string& code, std::string* error)
{
	sol::protected_function_result result = m_Impl->Lua.safe_script(code, sol::script_pass_on_error, "@console");
	if (!result.valid())
	{
		sol::error err = result;
		if (error) *error = err.what();
		ReportError("console", err.what());
		return false;
	}
	return true;
}
