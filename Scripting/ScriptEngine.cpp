#include "ScriptEngine.h"

#include <cmath>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sstream>

#include <Core/Utils/Utils.hpp>
#include <Platform/FileWatcher/FileWatcher.h>
#include <Platform/Input/Input.h>
#include <Platform/OS/PlatformUtils.h>

#include <fstream>

#if defined(TNGINE_OS_WINDOWS)
	#include <Windows.h>
#endif

namespace fs = std::filesystem;
using namespace TNgine;

namespace TNgine
{
	// Runtime instances of an entity's scripts, one per slot of its ScriptComponent (lives in the
	// scene registry, created by the engine).
	struct ScriptInstanceComponent
	{
		struct Item
		{
			Script* Instance = nullptr;    // owned; allocated by the script module
			std::string ClassName;
			bool Failed = false;
		};
		std::vector<Item> Items;
	};
}

namespace
{
	// Saved state / field values per entity and script slot.
	uint64 SlotKey(uint64 uuid, size_t slot) { return uuid ^ (static_cast<uint64>(slot) * 0x9E3779B97F4A7C15ull); }

	constexpr auto kSourceDebounce = std::chrono::milliseconds(250);
	constexpr auto kLibraryDebounce = std::chrono::milliseconds(500);
	constexpr uint32 kMaxLoadAttempts = 120;   // ~2 s at 60 FPS: the linker may still hold the file
	constexpr size_t kMaxErrors = 32;

	std::string NormalizePath(const std::string& path)
	{
		std::string key = fs::path(path).lexically_normal().generic_string();
#if defined(TNGINE_OS_WINDOWS) || defined(TNGINE_OS_MAC)
		std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
		return key;
	}

#if defined(TNGINE_OS_WINDOWS)
	// A debugger locks the PDB of every loaded module, and the linker then fails to rewrite it.
	// Like Live++ / cr.h: copy the PDB under a new name of the *same length* and patch the path
	// stored in the DLL copy (CodeView "RSDS" record) before loading it.
	// Returns the PDB copy, or an empty path if nothing was redirected.
	fs::path RedirectPdb(const fs::path& dllCopy, uint32 counter)
	{
		std::vector<char> image;
		{
			std::ifstream file(dllCopy, std::ios::binary | std::ios::ate);
			if (!file) return {};
			image.resize(static_cast<size_t>(file.tellg()));
			file.seekg(0);
			file.read(image.data(), static_cast<std::streamsize>(image.size()));
		}

		auto at = [&](size_t offset, size_t size) -> char* { return offset + size <= image.size() ? image.data() + offset : nullptr; };

		const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(at(0, sizeof(IMAGE_DOS_HEADER)));
		if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return {};

		const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(at(static_cast<size_t>(dos->e_lfanew), sizeof(IMAGE_NT_HEADERS64)));
		if (!nt || nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return {};

		const IMAGE_DATA_DIRECTORY& debugDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
		if (debugDir.VirtualAddress == 0 || debugDir.Size == 0) return {};

		const size_t sectionsOffset = static_cast<size_t>(dos->e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt->FileHeader.SizeOfOptionalHeader;
		const auto* sections = reinterpret_cast<const IMAGE_SECTION_HEADER*>(at(sectionsOffset, sizeof(IMAGE_SECTION_HEADER) * nt->FileHeader.NumberOfSections));
		if (!sections) return {};

		auto rvaToOffset = [&](DWORD rva) -> size_t
		{
			for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
			{
				const IMAGE_SECTION_HEADER& s = sections[i];
				const DWORD size = std::max(s.SizeOfRawData, s.Misc.VirtualSize);
				if (rva >= s.VirtualAddress && rva < s.VirtualAddress + size) return rva - s.VirtualAddress + s.PointerToRawData;
			}
			return 0;
		};

		const size_t entriesOffset = rvaToOffset(debugDir.VirtualAddress);
		const size_t entryCount = debugDir.Size / sizeof(IMAGE_DEBUG_DIRECTORY);

		for (size_t i = 0; i < entryCount; ++i)
		{
			const auto* entry = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(at(entriesOffset + i * sizeof(IMAGE_DEBUG_DIRECTORY), sizeof(IMAGE_DEBUG_DIRECTORY)));
			if (!entry || entry->Type != IMAGE_DEBUG_TYPE_CODEVIEW || entry->SizeOfData < 25) continue;

			// "RSDS" | GUID (16) | age (4) | null-terminated PDB path
			char* record = at(entry->PointerToRawData, entry->SizeOfData);
			if (!record || std::memcmp(record, "RSDS", 4) != 0) continue;

			char* pathField = record + 24;
			const size_t maxLength = entry->SizeOfData - 24;
			const std::string original(pathField, strnlen(pathField, maxLength));

			std::error_code ec;
			if (original.size() < 4 || !fs::exists(original, ec)) return {};

			// Same length: "...\SandboxScripts.pdb" -> "...\SandboxScripts.007".
			for (uint32 attempt = 0; attempt < 16; ++attempt)
			{
				char suffix[4];
				std::snprintf(suffix, sizeof(suffix), "%03u", (counter + attempt) % 1000u);
				std::string redirected = original;
				redirected.replace(redirected.size() - 3, 3, suffix);

				if (!fs::copy_file(original, redirected, fs::copy_options::overwrite_existing, ec))
				{
					continue; // locked by an earlier debugging session: try the next name
				}

				std::memcpy(pathField, redirected.data(), redirected.size());

				std::ofstream out(dllCopy, std::ios::binary | std::ios::trunc);
				out.write(image.data(), static_cast<std::streamsize>(image.size()));
				return out ? fs::path(redirected) : fs::path();
			}
			return {};
		}
		return {};
	}
#endif

	// Keeps the compiler lines worth showing (errors first), capped.
	std::string ExtractBuildErrors(const std::string& output)
	{
		std::istringstream stream(output);
		std::string line;
		std::string errors;
		int count = 0;
		while (std::getline(stream, line) && count < 12)
		{
			// Windows tools end lines with \r\n.
			while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
			{
				line.pop_back();
			}

			std::string lower = line;
			std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (lower.find("error") == std::string::npos || lower.find("0 error") != std::string::npos)
			{
				continue;
			}

			// Drop the MSBuild project suffix " [...vcxproj]".
			if (const size_t bracket = line.rfind(" ["); bracket != std::string::npos && !line.empty() && line.back() == ']')
			{
				line.erase(bracket);
			}

			// "C:\long\path\Rotator.cpp(14,42): error ..."  (MSVC)
			// "/long/path/Rotator.cpp:14:42: error: ..."    (GCC / Clang)  -> keep from the file name
			const size_t marker = line.find(": error");
			if (marker != std::string::npos)
			{
				const size_t slash = line.find_last_of("/\\", marker);
				if (slash != std::string::npos)
				{
					line.erase(0, slash + 1);
				}
			}

			errors += line + "\n";
			++count;
		}
		return errors.empty() ? output.substr(output.size() > 1500 ? output.size() - 1500 : 0) : errors;
	}
}

// ------------------------------------------------------------------------------------------------
// Host: engine services exposed to scripts
// ------------------------------------------------------------------------------------------------

class ScriptEngine::Host final : public IScriptHost
{
public:
	explicit Host(ScriptEngine& engine) : m_Engine(engine) {}

	void Log(ScriptLogLevel level, std::string_view message) override
	{
		switch (level)
		{
		case ScriptLogLevel::Info:    CLOG_INFO("[Script] {}", message); break;
		case ScriptLogLevel::Warning: CLOG_WARN("[Script] {}", message); break;
		case ScriptLogLevel::Error:   CLOG_ERROR("[Script] {}", message); break;
		}
	}

	bool KeyHeld(Key key) override { return !KeyboardBlocked() && Input::IsKeyPressed(key); }
	bool KeyDown(Key key) override { return !KeyboardBlocked() && Input::IsKeyDown(key); }
	bool KeyReleased(Key key) override { return !KeyboardBlocked() && Input::IsKeyReleased(key); }
	bool MouseHeld(MouseButton button) override { return !MouseBlocked() && Input::IsMouseButtonPressed(button); }
	bool MouseDown(MouseButton button) override { return !MouseBlocked() && Input::IsMouseButtonDown(button); }
	glm::vec2 MousePosition() override { return { Input::GetMouseX(), Input::GetMouseY() }; }
	glm::vec2 MouseDelta() override { return { Input::GetMouseDeltaX(), Input::GetMouseDeltaY() }; }
	float Scroll() override { return MouseBlocked() ? 0.0f : Input::GetScrollDelta(); }

	float DeltaTime() override { return m_Engine.GetDeltaTime(); }
	float Time() override { return m_Engine.GetCurrentScene() ? m_Engine.GetCurrentScene()->GetTime() : 0.0f; }

	Ref<Mesh> GetMesh(std::string_view name) override
	{
		return m_Engine.GetCallbacks().GetMesh ? m_Engine.GetCallbacks().GetMesh(name) : nullptr;
	}

	Entity InstantiatePrefab(Scene& scene, std::string_view path, const glm::vec3& position) override
	{
		return m_Engine.GetCallbacks().InstantiatePrefab ? m_Engine.GetCallbacks().InstantiatePrefab(scene, path, position) : Entity();
	}

	uint32_t PlaySound(std::string_view path, float volume, bool spatial, const glm::vec3& position) override
	{
		return m_Engine.GetCallbacks().PlaySound ? m_Engine.GetCallbacks().PlaySound(path, volume, spatial, position) : 0u;
	}

	void StopSound(uint32_t voice) override
	{
		if (m_Engine.GetCallbacks().StopSound) m_Engine.GetCallbacks().StopSound(voice);
	}

	void LoadScene(std::string_view path) override
	{
		if (m_Engine.GetCallbacks().LoadScene) m_Engine.GetCallbacks().LoadScene(path);
	}

	void SetPaused(bool paused) override
	{
		if (m_Engine.GetCallbacks().SetPaused) m_Engine.GetCallbacks().SetPaused(paused);
	}

	bool IsPaused() override
	{
		return m_Engine.GetCallbacks().IsPaused && m_Engine.GetCallbacks().IsPaused();
	}

	void Quit() override
	{
		if (m_Engine.GetCallbacks().Quit) m_Engine.GetCallbacks().Quit();
	}

	// Controls follow the keyboard rule: none while a UI text field (or the editor) has the input.
	bool ActionHeld(std::string_view action) override
	{
		const auto& cb = m_Engine.GetCallbacks();
		return !Blocked() && cb.ActionHeld && cb.ActionHeld(action);
	}

	bool ActionDown(std::string_view action) override
	{
		const auto& cb = m_Engine.GetCallbacks();
		return !Blocked() && cb.ActionDown && cb.ActionDown(action);
	}

	float Axis(std::string_view axis) override
	{
		const auto& cb = m_Engine.GetCallbacks();
		return !Blocked() && cb.Axis ? cb.Axis(axis) : 0.0f;
	}

	uint32_t PlayAudioSource(Entity entity, float volume) override
	{
		return m_Engine.GetCallbacks().PlayAudioSource && entity.IsValid() ? m_Engine.GetCallbacks().PlayAudioSource(entity, volume) : 0u;
	}

	Script* GetScriptAt(Entity entity, size_t index) override
	{
		if (!entity.IsValid()) return nullptr;
		const auto* instances = entity.GetScene()->GetRegistry().try_get<ScriptInstanceComponent>(entity.GetHandle());
		if (!instances) return nullptr;
		size_t found = 0;
		for (const auto& item : instances->Items)
		{
			if (!item.Instance || item.Failed) continue;
			if (found++ == index) return item.Instance;
		}
		return nullptr;
	}

	bool Blocked() const
	{
		const auto& cb = m_Engine.GetCallbacks();
		return cb.IsKeyboardBlocked && cb.IsKeyboardBlocked();
	}

private:
	bool KeyboardBlocked() const { return m_Engine.GetCallbacks().IsKeyboardBlocked && m_Engine.GetCallbacks().IsKeyboardBlocked(); }
	bool MouseBlocked() const { return m_Engine.GetCallbacks().IsMouseBlocked && m_Engine.GetCallbacks().IsMouseBlocked(); }

	ScriptEngine& m_Engine;
};

// ------------------------------------------------------------------------------------------------
// Lifetime
// ------------------------------------------------------------------------------------------------

ScriptEngine::ScriptEngine() : m_Host(std::make_unique<Host>(*this))
{
}

ScriptEngine::~ScriptEngine()
{
	if (m_WatcherSubscription)
	{
		FileSystem::FileWatcher::Instance().Unsubscribe(m_WatcherSubscription);
	}

	if (m_Build.valid())
	{
		m_Build.wait();
	}

	// Instances are code from the module: delete them before unloading it.
	if (m_ConnectedScene)
	{
		Scene* scene = m_ConnectedScene;
		Stop(*scene);
		scene->GetRegistry().on_destroy<ScriptInstanceComponent>().disconnect(this);
		scene->RemoveShutdownListener(this);
		m_ConnectedScene = nullptr;
	}

	m_Library.Unload();

	std::error_code ec;
	if (!m_LoadedCopy.empty())
	{
		fs::remove(m_LoadedCopy, ec);
	}
	if (!m_LoadedPdbCopy.empty())
	{
		fs::remove(m_LoadedPdbCopy, ec);
	}
}

void ScriptEngine::ReportError(const std::string& source, const std::string& message)
{
	CLOG_ERROR("[Script] {}: {}", source, message);
	m_Errors.push_front({ source, message });
	if (m_Errors.size() > kMaxErrors)
	{
		m_Errors.pop_back();
	}
}

// ------------------------------------------------------------------------------------------------
// Module loading
// ------------------------------------------------------------------------------------------------

bool ScriptEngine::LoadModule(const ScriptModuleDesc& desc)
{
	m_Desc = desc;

	// Leftovers of a previous run.
	std::error_code ec;
	fs::remove_all(fs::path(desc.Directory) / "HotReload", ec);

	// Compiler environment recorded at configure time (MSVC + Ninja / Makefiles):
	// without it, a rebuild launched from the game cannot find the standard headers.
	if (!desc.BuildEnvironmentFile.empty())
	{
		std::ifstream env(desc.BuildEnvironmentFile);
		std::string line;
		while (std::getline(env, line))
		{
			const size_t equal = line.find('=');
			if (equal != std::string::npos && equal > 0)
			{
				Platform::SetEnv(line.substr(0, equal).c_str(), line.substr(equal + 1));
			}
		}
	}

	if (m_HotReload && !m_WatcherSubscription)
	{
		auto& watcher = FileSystem::FileWatcher::Instance();
		const std::string sourceKey = desc.SourceDirectory.empty() ? std::string() : NormalizePath(desc.SourceDirectory) + "/";
		const std::string libraryKey = NormalizePath((fs::path(desc.Directory) / Platform::DynamicLibrary::PlatformFileName(desc.Name)).generic_string());

		m_WatcherSubscription = watcher.Subscribe([this, sourceKey, libraryKey](const FileSystem::FileChangeEvent& e)
		{
			const std::string key = NormalizePath(e.FilePath.String());

			if (!sourceKey.empty() && key.compare(0, sourceKey.size(), sourceKey) == 0)
			{
				const std::string ext = fs::path(key).extension().generic_string();
				if (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".inl")
				{
					m_SourcesDirty = true;
					m_LastChange = std::chrono::steady_clock::now();
				}
			}
			else if (key == libraryKey && e.Action != FileSystem::FileAction::Removed)
			{
				// Built from the IDE or another terminal.
				m_LibraryChanged = true;
				m_LastChange = std::chrono::steady_clock::now();
			}
		});

		if (!desc.SourceDirectory.empty() && !desc.BuildCommand.empty())
		{
			watcher.Watch(FileSystem::Path(desc.SourceDirectory));
		}
		watcher.Watch(FileSystem::Path(desc.Directory));
		watcher.Start();
	}

	if (!LoadLibraryCopy())
	{
		ReportError("module", "could not load " + Platform::DynamicLibrary::PlatformFileName(desc.Name) + " (build the '" + desc.Name + "' target)");
		return false;
	}

	m_ModuleVersion = 1;
	return true;
}

bool ScriptEngine::LoadLibraryCopy()
{
	const fs::path source = fs::path(m_Desc.Directory) / Platform::DynamicLibrary::PlatformFileName(m_Desc.Name);

	std::error_code ec;
	if (!fs::exists(source, ec))
	{
		return false;
	}

	// Load a copy: the original stays free for the linker to overwrite.
	const fs::path hotDirectory = fs::path(m_Desc.Directory) / "HotReload";
	fs::create_directories(hotDirectory, ec);

	const fs::path copy = hotDirectory / (source.stem().generic_string() + "-" + std::to_string(++m_CopyCounter) + source.extension().generic_string());
	if (!fs::copy_file(source, copy, fs::copy_options::overwrite_existing, ec))
	{
		return false; // still being written: retried next frame
	}

#if defined(TNGINE_OS_WINDOWS)
	const fs::path pdbCopy = RedirectPdb(copy, m_CopyCounter);
#endif

	Platform::DynamicLibrary library;
	std::string error;
	if (!library.Load(copy.generic_string(), &error))
	{
		fs::remove(copy, ec);
		ReportError("module", error);
		return false;
	}

	using VersionFn = uint32_t (*)();
	using ScriptsFn = const ScriptRegistration* (*)(uint32_t*);

	const auto version = library.GetFunction<VersionFn>("TNgine_ScriptApiVersion");
	const auto scripts = library.GetFunction<ScriptsFn>("TNgine_GetScripts");

	if (!version || !scripts)
	{
		ReportError("module", "entry points missing: add TNGINE_SCRIPT_MODULE() to one .cpp of the module");
		return false;
	}
	if (version() != TNGINE_SCRIPT_API_VERSION)
	{
		ReportError("module", "built against script API v" + std::to_string(version()) + ", engine expects v" + std::to_string(TNGINE_SCRIPT_API_VERSION));
		return false;
	}

	m_Factories.clear();
	uint32_t count = 0;
	const ScriptRegistration* registrations = scripts(&count);
	for (uint32_t i = 0; i < count; ++i)
	{
		m_Factories[registrations[i].Name] = registrations[i].Create;
	}

	// Swap: the previous library was already unloaded by UnloadModule.
	if (!m_LoadedCopy.empty())
	{
		fs::remove(m_LoadedCopy, ec);
	}
	if (!m_LoadedPdbCopy.empty())
	{
		fs::remove(m_LoadedPdbCopy, ec);   // fails harmlessly while a debugger still holds it
	}
	m_Library = std::move(library);
	m_LoadedCopy = copy.generic_string();
#if defined(TNGINE_OS_WINDOWS)
	m_LoadedPdbCopy = pdbCopy.generic_string();
#endif

	CLOG_INFO("[Script] module {} loaded: {} script class(es)", m_Desc.Name, count);
	return true;
}

void ScriptEngine::UnloadModule(Scene* scene, bool saveState)
{
	if (scene)
	{
		for (auto [handle, instances] : scene->GetRegistry().view<ScriptInstanceComponent>().each())
		{
			const uint64 uuid = scene->Wrap(handle).GetUUID();
			for (size_t slot = 0; slot < instances.Items.size(); ++slot)
			{
				auto& instance = instances.Items[slot];
				if (instance.Instance)
				{
					if (saveState)
					{
						ScriptState state;
						try
						{
							instance.Instance->OnSaveState(state);
						}
						catch (const std::exception& e)
						{
							ReportError(instance.ClassName, std::string("OnSaveState: ") + e.what());
						}
						m_SavedState[SlotKey(uuid, slot)] = std::move(state);

						// Field values survive the reload without any code in the script.
						ScriptFields fields;
						instance.Instance->CollectFields(fields);
						m_SavedFields[SlotKey(uuid, slot)] = ReadValues(fields);
					}

					delete instance.Instance;   // virtual destructor: runs the module's code
					instance.Instance = nullptr;
				}
				instance.Failed = false;        // new code, new chance
			}
		}
	}

	m_Factories.clear();
	m_Library.Unload();
}

Script* ScriptEngine::CreateInstance(const std::string& className)
{
	auto it = m_Factories.find(className);
	return it != m_Factories.end() ? it->second() : nullptr;
}

void ScriptEngine::ApplyValues(const ScriptFields& fields, const std::unordered_map<std::string, ScriptValue>& values, Scene* scene)
{
	for (const ScriptField& field : fields.Items())
	{
		auto it = values.find(field.Name);
		if (it == values.end() || !field.Value) continue;
		if (it->second.Type != KindOf(field.Type)) continue;   // the field changed type: keep its default
		const glm::vec4& v = it->second.Data;
		switch (field.Type)
		{
		case ScriptFieldType::Float: *static_cast<float*>(field.Value) = v.x; break;
		case ScriptFieldType::Int: *static_cast<int*>(field.Value) = static_cast<int>(std::lround(v.x)); break;
		case ScriptFieldType::Bool: *static_cast<bool*>(field.Value) = v.x != 0.0f; break;
		case ScriptFieldType::Vec3:
		case ScriptFieldType::Color: *static_cast<glm::vec3*>(field.Value) = glm::vec3(v); break;
		case ScriptFieldType::Entity:
			*static_cast<Entity*>(field.Value) = scene && it->second.Id != 0 ? scene->FindEntityByUUID(it->second.Id) : Entity();
			break;
		case ScriptFieldType::String: *static_cast<std::string*>(field.Value) = it->second.Text; break;
		}
	}
}

ScriptValue::Kind ScriptEngine::KindOf(ScriptFieldType type)
{
	if (type == ScriptFieldType::Bool) return ScriptValue::Kind::Bool;
	if (type == ScriptFieldType::Vec3 || type == ScriptFieldType::Color) return ScriptValue::Kind::Vector;
	if (type == ScriptFieldType::Entity) return ScriptValue::Kind::Entity;
	if (type == ScriptFieldType::String) return ScriptValue::Kind::Text;
	return ScriptValue::Kind::Number;
}

ScriptValue ScriptEngine::ReadValue(const ScriptField& field)
{
	ScriptValue value;
	value.Type = KindOf(field.Type);
	switch (field.Type)
	{
	case ScriptFieldType::Float: value.Data.x = *static_cast<const float*>(field.Value); break;
	case ScriptFieldType::Int: value.Data.x = static_cast<float>(*static_cast<const int*>(field.Value)); break;
	case ScriptFieldType::Bool: value.Data.x = *static_cast<const bool*>(field.Value) ? 1.0f : 0.0f; break;
	case ScriptFieldType::Vec3:
	case ScriptFieldType::Color: value.Data = glm::vec4(*static_cast<const glm::vec3*>(field.Value), 0.0f); break;
	case ScriptFieldType::Entity:
	{
		const Entity& entity = *static_cast<const Entity*>(field.Value);
		value.Id = entity.IsValid() ? entity.GetUUID() : 0;
		break;
	}
	case ScriptFieldType::String: value.Text = *static_cast<const std::string*>(field.Value); break;
	}
	return value;
}

std::unordered_map<std::string, ScriptValue> ScriptEngine::ReadValues(const ScriptFields& fields)
{
	std::unordered_map<std::string, ScriptValue> values;
	for (const ScriptField& field : fields.Items())
	{
		if (field.Value) values[field.Name] = ReadValue(field);
	}
	return values;
}

bool ScriptEngine::DescribeFields(const std::string& className, std::vector<FieldInfo>& out)
{
	out.clear();
	Script* temporary = CreateInstance(className);
	if (!temporary) return false;
	ScriptFields fields;
	temporary->CollectFields(fields);
	for (const ScriptField& field : fields.Items())
	{
		FieldInfo info;
		info.Name = field.Name;
		info.Type = field.Type;
		info.Min = field.Min;
		info.Max = field.Max;
		info.Speed = field.Speed;
		const ScriptValue value = ReadValue(field);
		info.Default = value.Data;   // entities: none by default
		info.DefaultText = value.Text;
		out.push_back(std::move(info));
	}
	delete temporary;   // module code (virtual destructor); never started, so no OnDestroy
	return true;
}

bool ScriptEngine::GetLiveFields(Scene& scene, Entity entity, ScriptFields& out, size_t slot)
{
	if (!entity.IsValid() || entity.GetScene() != &scene) return false;
	const ScriptInstanceComponent* instances = scene.GetRegistry().try_get<ScriptInstanceComponent>(entity.GetHandle());
	if (!instances || slot >= instances->Items.size() || !instances->Items[slot].Instance) return false;
	instances->Items[slot].Instance->CollectFields(out);
	return true;
}

void ScriptEngine::DrawGUI(Scene& scene, UI::Context& ui)
{
	auto& registry = scene.GetRegistry();
	for (auto [handle, instances] : registry.view<ScriptInstanceComponent>().each())
	{
		if (!scene.IsActive(scene.Wrap(handle))) continue;
		for (size_t slot = 0; slot < instances.Items.size(); ++slot)
		{
			auto& instance = instances.Items[slot];
			if (!instance.Instance || instance.Failed) continue;
			try
			{
				// Two copies of a script (or two scripts) on screen: separate widget ids.
				ui.PushID(static_cast<int32>(entt::to_integral(handle) * 16u + static_cast<uint32>(slot)));
				instance.Instance->OnGUI(ui);
				ui.PopID();
			}
			catch (const std::exception& e)
			{
				ui.PopID();
				ReportError(instance.ClassName, std::string("OnGUI: ") + e.what());
				instance.Failed = true;
			}
		}
	}
}

void ScriptEngine::DispatchAnimationEvents(Scene& scene)
{
	auto& registry = scene.GetRegistry();
	std::vector<std::pair<Entity, std::vector<std::string>>> fired;   // (a script may create or destroy entities)
	for (auto [handle, animator] : scene.View<AnimatorComponent>().each())
	{
		if (!animator.Fired.empty()) fired.push_back({ scene.Wrap(handle), std::move(animator.Fired) });
		animator.Fired.clear();
	}
	auto send = [&](Entity self, const std::string& name)
	{
		for (size_t slot = 0; self.IsValid(); ++slot)
		{
			ScriptInstanceComponent* instances = registry.try_get<ScriptInstanceComponent>(self.GetHandle());
			if (!instances || slot >= instances->Items.size()) break;
			auto& instance = instances->Items[slot];
			if (!instance.Instance || instance.Failed) continue;
			const std::string className = instance.ClassName;
			try
			{
				instance.Instance->OnAnimationEvent(name);
			}
			catch (const std::exception& error)
			{
				ReportError(className, error.what());
				ScriptInstanceComponent* current = self.IsValid() ? registry.try_get<ScriptInstanceComponent>(self.GetHandle()) : nullptr;
				if (current && slot < current->Items.size()) current->Items[slot].Failed = true;
			}
		}
	};
	for (const auto& [source, names] : fired)
	{
		std::vector<Entity> heard;
		for (Entity e = source; e; e = e.GetParent()) heard.push_back(e);
		for (const std::string& name : names)
		{
			for (Entity self : heard) send(self, name);
		}
	}
}

void ScriptEngine::DispatchCollisions(Scene& scene, const std::vector<Physics::CollisionEvent>& events)
{
	auto& registry = scene.GetRegistry();
	auto send = [&](Entity self, Entity other, const Physics::CollisionEvent& e)
	{
		if (!self.IsValid() || self.GetScene() != &scene) return;
		const bool begin = e.Type == Physics::CollisionEvent::Phase::Begin;
		// Every script of the entity hears it (by index: a callback may add or remove scripts).
		for (size_t slot = 0;; ++slot)
		{
			ScriptInstanceComponent* instances = registry.try_get<ScriptInstanceComponent>(self.GetHandle());
			if (!instances || slot >= instances->Items.size()) break;
			auto& instance = instances->Items[slot];
			if (!instance.Instance || instance.Failed) continue;
			Script* script = instance.Instance;
			const std::string className = instance.ClassName;
			try
			{
				if (e.Trigger) begin ? script->OnTriggerEnter(other) : script->OnTriggerExit(other);
				else begin ? script->OnCollisionEnter(other) : script->OnCollisionExit(other);
			}
			catch (const std::exception& error)
			{
				ReportError(className, error.what());
				if (ScriptInstanceComponent* current = registry.try_get<ScriptInstanceComponent>(self.GetHandle()); current && slot < current->Items.size())
				{
					current->Items[slot].Failed = true;
				}
			}
		}
	};
	for (const Physics::CollisionEvent& e : events)
	{
		send(e.A, e.B, e);
		send(e.B, e.A, e);
	}
}

bool ScriptEngine::IsValidClassName(const std::string& name)
{
	if (name.empty() || name.size() > 64 || !(std::isalpha(static_cast<unsigned char>(name[0])) || name[0] == '_')) return false;
	for (char c : name)
	{
		if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
	}
	static const char* reserved[] = { "Script", "Entity", "Scene", "class", "struct", "int", "float", "bool", "void", "new", "delete", "return" };
	return std::none_of(std::begin(reserved), std::end(reserved), [&](const char* r) { return name == r; });
}

std::string ScriptEngine::ScriptTemplate(const std::string& className)
{
	std::string code = R"cpp(#include <ScriptAPI/Script.h>

using namespace TNgine;

// Public variables show in the editor's inspector; TNGINE_FIELD() shows private ones.
class $NAME : public Script
{
public:
	float Speed = 1.0f;

	void OnCreate() override
	{
	}

	void OnUpdate(float dt) override
	{
		(void)dt;
	}
};

TNGINE_SCRIPT($NAME)
)cpp";
	for (size_t at = code.find("$NAME"); at != std::string::npos; at = code.find("$NAME", at + className.size()))
	{
		code.replace(at, 5, className);
	}
	return code;
}

bool ScriptEngine::CreateScript(const std::string& className, std::string* path, std::string* error)
{
	auto fail = [&](const std::string& reason) { if (error) *error = reason; return false; };
	if (m_Desc.SourceDirectory.empty()) return fail("live coding is off: no script folder to write to");
	if (!IsValidClassName(className)) return fail("'" + className + "' is not a valid C++ class name");
	if (m_Factories.count(className) || !FindScriptSource(className).empty()) return fail("a script named " + className + " already exists");

	const fs::path file = fs::path(std::u8string(m_Desc.SourceDirectory.begin(), m_Desc.SourceDirectory.end())) / (className + ".cpp");
	std::error_code ec;
	if (fs::exists(file, ec)) return fail(className + ".cpp already exists");
	std::ofstream out(file, std::ios::binary | std::ios::trunc);
	out << ScriptTemplate(className);
	if (!out) return fail("cannot write " + file.generic_string());
	out.close();
	if (path) *path = file.generic_string();
	CLOG_INFO("[Script] created {}", file.generic_string());
	m_SourcesDirty = true;   // also seen by the watcher: rebuild soon
	m_LastChange = std::chrono::steady_clock::now();
	return true;
}

std::string ScriptEngine::FindScriptSource(const std::string& className) const
{
	if (m_Desc.SourceDirectory.empty() || className.empty()) return {};
	const std::string needle = "TNGINE_SCRIPT(" + className + ")";
	std::error_code ec;
	const fs::path root(std::u8string(m_Desc.SourceDirectory.begin(), m_Desc.SourceDirectory.end()));
	for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
	{
		const std::string ext = it->path().extension().string();
		if (!it->is_regular_file() || (ext != ".cpp" && ext != ".h" && ext != ".hpp")) continue;
		std::ifstream in(it->path(), std::ios::binary);
		std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		// Ignore spaces inside the macro call: TNGINE_SCRIPT( Name ).
		text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return c == ' ' || c == '\t'; }), text.end());
		if (text.find(needle) != std::string::npos) return it->path().generic_string();
	}
	return {};
}

std::vector<std::string> ScriptEngine::GetScriptNames() const
{
	std::vector<std::string> names;
	for (const auto& [name, factory] : m_Factories) names.push_back(name);
	std::sort(names.begin(), names.end());
	return names;
}

// ------------------------------------------------------------------------------------------------
// Live coding: watch sources -> build -> reload
// ------------------------------------------------------------------------------------------------

void ScriptEngine::RequestRebuild()
{
	if (m_Desc.BuildCommand.empty())
	{
		m_ReloadRequested = true;
		return;
	}
	StartBuild();
}

void ScriptEngine::StartBuild()
{
	if (m_Build.valid())
	{
		m_BuildQueued = true;   // rebuild again once the current build ends
		return;
	}

	CLOG_INFO("[Script] compiling {}...", m_Desc.Name);
	const std::string command = m_Desc.BuildCommand;
	m_Build = std::async(std::launch::async, [command]()
	{
		std::string output;
		const int code = Platform::RunProcess(command, output);
		return std::make_pair(code, output);
	});
}

void ScriptEngine::PollBuild()
{
	if (!m_Build.valid() || m_Build.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
	{
		return;
	}

	auto [code, output] = m_Build.get();
	if (code == 0)
	{
		CLOG_INFO("[Script] {} compiled", m_Desc.Name);
		m_ReloadRequested = true;
		m_ReloadAttempts = 0;
		std::erase_if(m_Errors, [](const ScriptError& e) { return e.Source == "build"; });
	}
	else
	{
		ReportError("build", ExtractBuildErrors(output));
	}

	m_LibraryChanged = false;   // our own build: handled above

	if (m_BuildQueued)
	{
		m_BuildQueued = false;
		StartBuild();
	}
}

void ScriptEngine::ProcessFileChanges()
{
	const auto now = std::chrono::steady_clock::now();

	if (m_SourcesDirty && now - m_LastChange >= kSourceDebounce)
	{
		m_SourcesDirty = false;
		StartBuild();
	}

	if (m_LibraryChanged)
	{
		if (m_Build.valid())
		{
			m_LibraryChanged = false;   // written by our build
		}
		else if (now - m_LastChange >= kLibraryDebounce)
		{
			m_LibraryChanged = false;
			m_ReloadRequested = true;
			m_ReloadAttempts = 0;
		}
	}
}

// ------------------------------------------------------------------------------------------------
// Scene binding
// ------------------------------------------------------------------------------------------------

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

	// Entity destroyed / script removed: OnDestroy, then delete (module code).
	scene.GetRegistry().on_destroy<ScriptInstanceComponent>().connect<&ScriptEngine::OnInstanceDestroyed>(*this);

	// The scene is going away or being cleared: stop its scripts while every entity still exists.
	// (After a Clear() the listener is still registered: replace it rather than adding a second one.)
	scene.RemoveShutdownListener(this);
	scene.AddShutdownListener(this, [this, &scene]()
	{
		m_CurrentScene = &scene;
		scene.GetRegistry().clear<ScriptInstanceComponent>();
		scene.GetRegistry().on_destroy<ScriptInstanceComponent>().disconnect(this);
		if (m_ConnectedScene == &scene) m_ConnectedScene = nullptr;
		if (m_CurrentScene == &scene) m_CurrentScene = nullptr;
	});

	m_ConnectedScene = &scene;
}

void ScriptEngine::DestroyInstance(ScriptEngine& engine, Script*& instance, const std::string& className, bool failed)
{
	if (!instance) return;
	if (!failed)
	{
		try
		{
			instance->OnDestroy();
		}
		catch (const std::exception& e)
		{
			engine.ReportError(className, std::string("OnDestroy: ") + e.what());
		}
	}
	delete instance;
	instance = nullptr;
}

void ScriptEngine::OnInstanceDestroyed(ScriptEngine& engine, entt::registry& registry, entt::entity handle)
{
	ScriptInstanceComponent& instances = registry.get<ScriptInstanceComponent>(handle);
	for (auto& item : instances.Items) DestroyInstance(engine, item.Instance, item.ClassName, item.Failed);
}

void ScriptEngine::UpdateModule(Scene& scene)
{
	Connect(scene);
	m_CurrentScene = &scene;

	if (m_HotReload)
	{
		ProcessFileChanges();
		PollBuild();
	}

	// ---- Swap the module ----
	if (m_ReloadRequested)
	{
		if (m_Library.IsLoaded())
		{
			UnloadModule(&scene, true);
		}

		if (LoadLibraryCopy())
		{
			m_ReloadRequested = false;
			++m_ModuleVersion;
			CLOG_INFO("[Script] hot reload #{} done", m_ModuleVersion - 1);
		}
		else if (++m_ReloadAttempts > kMaxLoadAttempts)
		{
			m_ReloadRequested = false;
			ReportError("module", "hot reload failed: library still locked or missing");
		}
	}
}

void ScriptEngine::Update(Scene& scene, float dt)
{
	UpdateModule(scene);

	m_DeltaTime = dt;
	scene.AdvanceTime(dt);

	if (!m_Library.IsLoaded())
	{
		scene.FlushDestroyed();   // scripts paused until the module loads
		return;
	}

	entt::registry& registry = scene.GetRegistry();

	// Snapshot: scripts may create entities (and attach scripts) while we iterate.
	std::vector<entt::entity> scripted;
	for (auto [handle, script] : registry.view<ScriptComponent>().each())
	{
		scripted.push_back(handle);
	}

	// Creates and starts the script of one slot (values from the editor, carried over a reload).
	auto start = [&](ScriptInstanceComponent::Item& instance, Entity self, size_t slot, const ScriptState* state)
	{
		if (instance.ClassName.empty())
		{
			instance.Failed = true;   // no class chosen yet: nothing to run, nothing to report
			return;
		}
		instance.Instance = CreateInstance(instance.ClassName);
		if (!instance.Instance)
		{
			ReportError(instance.ClassName, "no script class with this name in " + m_Desc.Name);
			instance.Failed = true;
			return;
		}

		instance.Instance->m_Entity = self;
		instance.Instance->m_Host = m_Host.get();

		// Values set in the editor (saved with the scene) before the script starts; after a hot
		// reload, the values the fields had (edited live, or changed by the script) win.
		const ScriptComponent* component = self.TryGetComponent<ScriptComponent>();
		const ScriptComponent::ValueMap* values = component && slot < component->Count() ? &component->ValuesAt(slot) : nullptr;
		auto carried = state ? m_SavedFields.find(SlotKey(self.GetUUID(), slot)) : m_SavedFields.end();
		if ((values && !values->empty()) || carried != m_SavedFields.end())
		{
			ScriptFields fields;
			instance.Instance->CollectFields(fields);
			if (values) ApplyValues(fields, *values, self.GetScene());
			if (carried != m_SavedFields.end()) ApplyValues(fields, carried->second, self.GetScene());
		}

		Script* script = instance.Instance;
		const std::string className = instance.ClassName;
		try
		{
			if (state) script->OnHotReload(*state);
			else script->OnCreate();
		}
		catch (const std::exception& e)
		{
			ReportError(className, e.what());
			instance.Failed = true;
		}
	};

	size_t running = 0;

	for (entt::entity handle : scripted)
	{
		if (!registry.valid(handle) || !registry.all_of<ScriptComponent>(handle))
		{
			continue;
		}

		Entity self = scene.Wrap(handle);
		if (!scene.IsActive(self))
		{
			continue;   // inactive entities run no script (started when they become active)
		}

		// The instances follow the component's slots: removed or changed slots stop (OnDestroy),
		// new ones start.
		std::vector<std::string> classes;
		{
			const ScriptComponent& component = registry.get<ScriptComponent>(handle);
			for (size_t i = 0; i < component.Count(); ++i) classes.push_back(component.ClassAt(i));
		}
		if (!registry.all_of<ScriptInstanceComponent>(handle)) registry.emplace<ScriptInstanceComponent>(handle);
		{
			auto& items = registry.get<ScriptInstanceComponent>(handle).Items;
			while (items.size() > classes.size())
			{
				ScriptInstanceComponent::Item gone = items.back();
				items.pop_back();
				DestroyInstance(*this, gone.Instance, gone.ClassName, gone.Failed);
			}
			for (size_t slot = 0; slot < classes.size(); ++slot)
			{
				if (slot < items.size() && items[slot].ClassName != classes[slot])
				{
					DestroyInstance(*this, items[slot].Instance, items[slot].ClassName, items[slot].Failed);
					items[slot] = {};
					items[slot].ClassName = classes[slot];
				}
			}
		}

		for (size_t slot = 0; slot < classes.size(); ++slot)
		{
			// Fetched again each time: scripts may add components (the storage moves).
			auto* instances = registry.try_get<ScriptInstanceComponent>(handle);
			if (!instances) break;
			if (slot >= instances->Items.size())
			{
				ScriptInstanceComponent::Item created;
				created.ClassName = classes[slot];
				instances->Items.push_back(created);
				start(instances->Items.back(), self, slot, nullptr);
			}
			else if (!instances->Items[slot].Instance && !instances->Items[slot].Failed)
			{
				// New in this slot, or recreated after a hot reload.
				auto saved = m_SavedState.find(SlotKey(self.GetUUID(), slot));
				start(instances->Items[slot], self, slot, saved != m_SavedState.end() ? &saved->second : nullptr);
			}

			instances = registry.try_get<ScriptInstanceComponent>(handle);
			if (!instances || slot >= instances->Items.size()) break;
			auto& instance = instances->Items[slot];
			if (instance.Failed || !instance.Instance) continue;
			++running;

			Script* script = instance.Instance;
			try
			{
				script->OnUpdate(dt);
			}
			catch (const std::exception& e)
			{
				ReportError(classes[slot], e.what());
				if (auto* current = registry.try_get<ScriptInstanceComponent>(handle); current && slot < current->Items.size())
				{
					current->Items[slot].Failed = true;
				}
			}
		}
	}

	m_SavedState.clear();
	m_SavedFields.clear();

	// Scripts removed from an entity: stop them.
	std::vector<entt::entity> orphans;
	for (auto [handle, instance] : registry.view<ScriptInstanceComponent>().each())
	{
		if (!registry.all_of<ScriptComponent>(handle)) orphans.push_back(handle);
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
	scene.GetRegistry().clear<ScriptInstanceComponent>();   // OnDestroy + delete for each
	m_RunningScripts = 0;
}
