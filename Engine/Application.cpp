#include <Render/Texture/TextureCompression.h>
#include "Application.h"
#include <Core/Logging/LogHistory.h>
#include <Core/Utils/Profiler.h>
#include "InputActions.h"

#include <UI/Native/UIContext.h>
#include <UI/Native/UIRenderer.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <Platform/Input/Input.h>
#include <Platform/Window/WindowFactory.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>
#include <Platform/FileWatcher/FileWatcher.h>
#include <Platform/OS/PlatformUtils.h>

namespace TNgine
{
	// BackendRegistration.cpp: registers every backend compiled into this build.
	void RegisterBuiltinBackends();

	Application* Application::s_Instance = nullptr;

	namespace
	{
		using Clock = std::chrono::steady_clock;

		float64 NowSeconds()
		{
			return std::chrono::duration<float64>(Clock::now().time_since_epoch()).count();
		}

		void ApplyCommandLine(ApplicationSpecification& spec)
		{
			for (const std::string& arg : spec.CommandLineArgs)
			{
				if (arg == "--vulkan")                          spec.GraphicsAPI = Backend::Vulkan;
				else if (arg == "--d3d12" || arg == "--dx12")   spec.GraphicsAPI = Backend::DirectX12;
				else if (arg == "--opengl" || arg == "--gl")    spec.GraphicsAPI = Backend::OpenGL;
				else if (arg == "--metal")                      spec.GraphicsAPI = Backend::Metal;
				else if (arg == "--novsync")                    spec.VSync = false;
				else if (arg == "--validation")                 spec.EnableValidation = true;
				else if (arg == "--no-validation")              spec.EnableValidation = false;
				else if (arg == "--no-hot-reload")              spec.EnableHotReload = false;
				else if (arg.rfind("--quality=", 0) == 0)       spec.Quality = QualityLevelFromString(arg.substr(10), spec.Quality);
				else if (arg.rfind("--render-scale=", 0) == 0)  spec.RenderScale = static_cast<float32>(std::atof(arg.c_str() + 15));
			}
		}
	}
}

TNgine::Application::Application(const ApplicationSpecification& spec) : m_Specification(spec)
{
	TNGINE_ASSERT(s_Instance == nullptr, "Only one Application can exist");
	s_Instance = this;

	ApplyCommandLine(m_Specification);

	if (!Init())
	{
		CLOG_ERROR("Application initialization failed");
		ReportStartupFailure();
	}
}

void TNgine::Application::ReportStartupFailure() const
{
	// What the log says about it: the last warnings and errors.
	std::vector<Core::LogEntry> entries;
	Core::LogHistory::Instance().Snapshot(entries);
	std::vector<std::string> reasons;
	for (const Core::LogEntry& entry : entries)
	{
		if (entry.Level >= Core::LogLevel::Warning && entry.Message.rfind("[Audio]", 0) != 0) reasons.push_back(entry.Message);
	}
	constexpr size_t kMost = 6;
	std::string text = "The engine could not start.\n\n";
	for (size_t i = reasons.size() > kMost ? reasons.size() - kMost : 0; i < reasons.size(); ++i) text += "- " + reasons[i] + "\n";
	text += "\nThe graphics card needs a driver with Vulkan 1.2, dynamic rendering and descriptor indexing (any Vulkan 1.3 driver has the first two). "
		"Install the newest driver from its maker (Intel, AMD, NVIDIA) rather than the one from Windows Update, then restart.\n\nLog: "
		+ (Platform::GetExecutableDirectory() / "TNgine.log").String();
	Platform::ShowError(m_Specification.Name, text);
}

TNgine::Application::~Application()
{
	Shutdown();
	s_Instance = nullptr;
}

bool TNgine::Application::Init()
{
	const FileSystem::Path exeDir = Platform::GetExecutableDirectory();

	Core::Log::Instance().Create((exeDir / "TNgine.log").String());
	CLOG_INFO("==== {} ====", m_Specification.Name);

	m_StartTime = NowSeconds();

	uint32 workers = m_Specification.WorkerThreads;
	if (workers == 0)
	{
		workers = std::max(1u, ThreadUtils::GetHardwareThreadCount() - 1);
	}
	JobSystem::Init(workers);

	MountContent();
	InputActions::Get().LoadFile();   // the game's controls (Assets://Input.json, else the defaults)
	m_Audio = std::make_unique<AudioEngine>(m_Specification.EnableAudio);

	// ---- Window ----
	m_Window = WindowFactory::Create(m_EventBus);

	WindowCreateInfo windowInfo = m_Specification.Window;
	if (windowInfo.Title.empty() || windowInfo.Title == "TNgine")
	{
		windowInfo.Title = m_Specification.Name;
	}
	windowInfo.ClientAPI = m_Specification.GraphicsAPI == Backend::OpenGL ? WindowClientAPI::OpenGL : WindowClientAPI::None;

	if (!m_Window->Create(windowInfo))
	{
		return false;
	}

	// ---- Rendering device ----
	RegisterBuiltinBackends();

	RHIDeviceDesc deviceDesc;
	deviceDesc.API = m_Specification.GraphicsAPI;
	deviceDesc.Window = m_Window.get();
	deviceDesc.VSync = m_Specification.VSync;
	deviceDesc.EnableValidation = m_Specification.EnableValidation;
	deviceDesc.PipelineCachePath = (exeDir / "Cache" / "pipeline_cache.bin").String();

	m_Device = RHIDevice::Create(deviceDesc);
	if (!m_Device)
	{
		return false;
	}

	m_Quality = RenderQuality::Get(ResolveQuality(m_Specification.Quality, m_Device->GetAdapterInfo()));
	if (m_Specification.RenderScale > 0.0f) m_Quality.RenderScale = std::clamp(m_Specification.RenderScale, kSmallestRenderScale, 1.0f);
	CLOG_INFO("Render quality: {} (3D at {:.0f}% of the size)", ToString(m_Quality.Level), m_Quality.RenderScale * 100.0f);

	// ---- Shaders + hot reload ----
	ShaderCompiler::SetCacheDirectory(exeDir / "Cache" / "Shaders");
	TextureCompression::SetCacheDirectory(std::filesystem::path((exeDir / "Cache" / "Textures").String()));

	m_ShaderLibrary = std::make_unique<ShaderLibrary>(*m_Device);
	m_ShaderLibrary->SetHotReloadEnabled(m_Specification.EnableHotReload);

	if (m_Specification.EnableHotReload)
	{
		auto& watcher = FileSystem::FileWatcher::Instance();

		m_FileWatcherSubscription = watcher.Subscribe([this](const FileSystem::FileChangeEvent& e)
		{
			if (e.Action != FileSystem::FileAction::Removed)
			{
				m_ShaderLibrary->OnFileChanged(e.FilePath);
			}
		});

		for (const FileSystem::Path& root : FileSystem::VirtualFileSystem::Instance().GetMountedDiskRoots())
		{
			watcher.Watch(root);
		}
		watcher.Start();

		if (!ShaderCompiler::IsAvailable(m_Device->GetShaderFormat()))
		{
			CLOG_WARN("Hot reload: no shader compiler found (install the Vulkan SDK / set TNGINE_GLSLC); only precompiled shaders will load");
		}
	}

	// ---- Events ----
	m_EventSubscriptions.push_back(m_EventBus.FramebufferResize.Subscribe([this](const FramebufferResizeEvent& e)
	{
		OnFramebufferResize(e.Width, e.Height);
	}));

	m_EventSubscriptions.push_back(m_EventBus.WindowClose.Subscribe([this](const WindowCloseEvent&)
	{
		Close();
	}));

	m_Running = true;

	// ---- UI ----
	if (m_Specification.EnableEngineUI)
	{
		m_UIFont = std::make_unique<UI::Font>();
		if (m_UIFont->LoadDefault(*m_Device))
		{
			m_UIContext = std::make_unique<UI::Context>();
			m_UIContext->SetFont(m_UIFont.get());
			m_UIRenderer = std::make_unique<UI::UIRenderer>(*m_Device, *m_ShaderLibrary);

			m_UIContext->GetClipboardText = [this]() { return std::string(m_Window->GetClipboardText()); };
			m_UIContext->SetClipboardText = [this](const std::string& text) { m_Window->SetClipboardText(text.c_str()); };

			// Key presses (with repeats) and typed characters, in order, for text fields.
			m_EventSubscriptions.push_back(m_EventBus.KeyPressed.Subscribe([this](const KeyPressedEvent& e)
			{
				m_PendingUIKeys.push_back(e);
			}));
			m_EventSubscriptions.push_back(m_EventBus.KeyTyped.Subscribe([this](const KeyTypedEvent& e)
			{
				m_PendingUIChars.push_back(e.Codepoint);
			}));
		}
		else
		{
			CLOG_WARN("Engine UI disabled: no font available");
			m_UIFont.reset();
		}
	}

	return true;
}

void TNgine::Application::MountContent()
{
	auto& vfs = FileSystem::VirtualFileSystem::Instance();

	const std::filesystem::path exeDir(Platform::GetExecutableDirectory().String());
	const std::filesystem::path buildAssets = exeDir / "Assets";

	std::filesystem::path sourceAssets;
#if defined(TNGINE_SOURCE_CONTENT_DIR)
	// Development builds read straight from the repository: editing a file under
	// Content/ is picked up live, no rebuild or copy needed.
	if (m_Specification.EnableHotReload && std::filesystem::is_directory(TNGINE_SOURCE_CONTENT_DIR))
	{
		sourceAssets = std::filesystem::path(TNGINE_SOURCE_CONTENT_DIR);
	}
#endif

	struct Alias { const char* Root; const char* SubDir; };
	const Alias aliases[] = {
		{ "Assets://",   "" },
		{ "Shaders://",  "Shaders" },
		{ "Textures://", "Textures" },
		{ "Models://",   "Models" },
		{ "Audio://",    "Audio" },
		{ "Fonts://",    "Fonts" },
		{ "Scenes://",   "Scenes" },
		{ "Prefabs://",  "Prefabs" },
		{ "Materials://", "Materials" },
	};

	for (const Alias& alias : aliases)
	{
		// Mounted first = lowest priority.
		const std::filesystem::path build = alias.SubDir[0] ? buildAssets / alias.SubDir : buildAssets;
		if (std::filesystem::is_directory(build))
		{
			vfs.Mount(alias.Root, std::make_shared<FileSystem::DiskFileProvider>(FileSystem::Path(build.generic_string() + "/")));
		}

		if (!sourceAssets.empty())
		{
			const std::filesystem::path source = alias.SubDir[0] ? sourceAssets / alias.SubDir : sourceAssets;
			if (std::filesystem::is_directory(source))
			{
				vfs.Mount(alias.Root, std::make_shared<FileSystem::DiskFileProvider>(FileSystem::Path(source.generic_string() + "/")));
			}
		}
	}

	if (!sourceAssets.empty())
	{
		CLOG_INFO("Content: {} (live, hot reload)", sourceAssets.generic_string());
	}
	else
	{
		CLOG_INFO("Content: {}", buildAssets.generic_string());
	}
}

void TNgine::Application::PushLayerInternal(std::unique_ptr<Layer> layer, bool overlay)
{
	Layer* raw = layer.get();

	if (overlay)
	{
		m_Layers.push_back(std::move(layer));
	}
	else
	{
		m_Layers.insert(m_Layers.begin() + m_OverlayInsertIndex, std::move(layer));
		++m_OverlayInsertIndex;
	}

	if (IsValid())
	{
		raw->OnAttach();
	}
}

void TNgine::Application::PopLayer(Layer* layer)
{
	auto it = std::find_if(m_Layers.begin(), m_Layers.end(), [layer](const std::unique_ptr<Layer>& l) { return l.get() == layer; });
	if (it == m_Layers.end())
	{
		return;
	}

	const size_t index = static_cast<size_t>(std::distance(m_Layers.begin(), it));
	(*it)->OnDetach();
	m_Layers.erase(it);

	if (index < m_OverlayInsertIndex)
	{
		--m_OverlayInsertIndex;
	}
}

void TNgine::Application::Run()
{
	if (!IsValid())
	{
		CLOG_ERROR("Application is not valid, nothing to run (see errors above)");
		return;
	}

	auto lastFrame = Clock::now();

	while (m_Running && !m_Window->ShouldClose())
	{
		Profiler::Get().EndFrame();     // the previous frame, whole (nothing when it is the first)
		Profiler::Get().BeginFrame();
		const auto now = Clock::now();
		// Clamp: a breakpoint or a window drag must not produce a huge simulation step.
		const float32 dt = std::min(std::chrono::duration<float32>(now - lastFrame).count(), 0.1f);
		lastFrame = now;

		if (m_Window->IsMinimized())
		{
			m_Window->WaitEvents();   // sleep instead of spinning at 100% CPU
		}
		else
		{
			m_Window->PollEvents();
		}

		m_EventBus.Dispatch();
		FileSystem::FileWatcher::Instance().Dispatch();
		m_ShaderLibrary->Update();

		// Built-in developer shortcuts (not while typing in a UI text field).
		const bool uiHasKeyboard = IsUIUsingKeyboard();
		if (!uiHasKeyboard)
		{
			if (Input::IsKeyDown(Key::F5))
			{
				CLOG_INFO("F5: reloading all shaders");
				m_ShaderLibrary->ReloadAll();
			}
			if (Input::IsKeyDown(Key::F10))
			{
				m_Window->SetVideoMode(WindowMode::Borderless);
			}
			if (Input::IsKeyDown(Key::F11))
			{
				m_Window->SetVideoMode(WindowMode::Fullscreen);
			}
		}

		for (auto& layer : m_Layers)
		{
			layer->OnUpdate(dt);
		}

		bool frameStarted = false;
		{
			TNGINE_PROFILE("Wait for GPU");   // the frame in flight before this one finishing (VSync too)
			frameStarted = m_Device->BeginFrame();
		}
		if (frameStarted)
		{
			RHICommandList& cmd = m_Device->GetCommandList();

			for (auto& layer : m_Layers)
			{
				layer->OnRender(cmd);
			}

			const auto uiStart = Clock::now();
			RenderEngineUI(cmd, dt);

			if (m_UIContext)
			{
				CursorShape shape = CursorShape::Arrow;
				switch (m_UIContext->GetCursor())
				{
				case UI::CursorKind::Hand:       shape = CursorShape::Hand; break;
				case UI::CursorKind::Text:       shape = CursorShape::TextInput; break;
				case UI::CursorKind::ResizeEW:   shape = CursorShape::ResizeEW; break;
				case UI::CursorKind::ResizeNS:   shape = CursorShape::ResizeNS; break;
				case UI::CursorKind::ResizeNWSE: shape = CursorShape::ResizeNWSE; break;
				default: break;
				}
				m_Window->SetCursorShape(shape);
			}

			Profiler::Get().Record("UI", std::chrono::duration<float, std::milli>(Clock::now() - uiStart).count());
			TNGINE_PROFILE("Present");
			m_Device->EndFrame();
		}

		// Keyboard events are per frame, rendered or not.
		m_PendingUIKeys.clear();
		m_PendingUIChars.clear();

		Input::Update();
		UpdateTitle(dt);
	}
}

void TNgine::Application::RenderEngineUI(RHICommandList& cmd, float32 dt)
{
	if (!m_UIContext)
	{
		return;
	}

	// Layout space = window coordinates / DPI scale, so sizes are DPI independent.
	const float32 contentScale = std::max(0.5f, m_Window->GetContentScale());
	uint32 fbWidth = 0, fbHeight = 0;
	m_Window->GetFramebufferSize(fbWidth, fbHeight);
	const float32 windowWidth = static_cast<float32>(std::max(1u, m_Window->GetWidth()));
	const float32 framebufferScale = static_cast<float32>(fbWidth) / windowWidth;

	UI::FrameInput input;
	input.Scale = contentScale * framebufferScale;
	input.DisplaySize = { static_cast<float32>(fbWidth) / input.Scale, static_cast<float32>(fbHeight) / input.Scale };
	input.DeltaTime = dt;
	input.MousePosition = { Input::GetMouseX() / contentScale, Input::GetMouseY() / contentScale };
	input.MouseDown[0] = Input::IsMouseButtonPressed(MouseButton::Left);
	input.MouseDown[1] = Input::IsMouseButtonPressed(MouseButton::Right);
	input.MouseDown[2] = Input::IsMouseButtonPressed(MouseButton::Middle);
	input.MouseWheel = Input::GetScrollDelta();

	// Shortcuts use Cmd on macOS, Ctrl elsewhere.
#if defined(TNGINE_OS_MAC)
	constexpr uint8 kShortcutModifier = KeyMod_Super;
#else
	constexpr uint8 kShortcutModifier = KeyMod_Control;
#endif

	for (const KeyPressedEvent& event : m_PendingUIKeys)
	{
		// Modifiers as they were when the key went down.
		const bool ctrl = (event.Mods & kShortcutModifier) != 0;
		const bool shift = (event.Mods & KeyMod_Shift) != 0;

		UI::KeyCode code = UI::KeyCode::None;
		switch (static_cast<Key>(event.Key))
		{
		case Key::Left:      code = UI::KeyCode::Left; break;
		case Key::Right:     code = UI::KeyCode::Right; break;
		case Key::Up:        code = UI::KeyCode::Up; break;
		case Key::Down:      code = UI::KeyCode::Down; break;
		case Key::Home:      code = UI::KeyCode::Home; break;
		case Key::End:       code = UI::KeyCode::End; break;
		case Key::Backspace: code = UI::KeyCode::Backspace; break;
		case Key::Delete:    code = UI::KeyCode::Delete; break;
		case Key::Enter:
		case Key::KPEnter:   code = UI::KeyCode::Enter; break;
		case Key::Escape:    code = UI::KeyCode::Escape; break;
		case Key::Tab:       code = UI::KeyCode::Tab; break;
		case Key::Space:     code = UI::KeyCode::Space; break;
		default:
			// Letters as printed on the keyboard (Ctrl+A / C / V / X on any layout).
			if (static_cast<Key>(event.Key) == Input::LetterKey('a')) code = UI::KeyCode::A;
			else if (static_cast<Key>(event.Key) == Input::LetterKey('c')) code = UI::KeyCode::C;
			else if (static_cast<Key>(event.Key) == Input::LetterKey('v')) code = UI::KeyCode::V;
			else if (static_cast<Key>(event.Key) == Input::LetterKey('x')) code = UI::KeyCode::X;
			break;
		}

		if (code != UI::KeyCode::None)
		{
			input.Keys.push_back({ code, shift, ctrl });
		}
	}
	input.Characters = m_PendingUIChars;

	// The first gamepad moves through menus: the D-pad or its left stick pushed (repeating while
	// held), A presses, B goes back.
	if (const int32 pad = Input::FirstGamepad(); pad >= 0)
	{
		const float x = Input::GetGamepadAxis(GamepadAxis::LeftX, pad), y = Input::GetGamepadAxis(GamepadAxis::LeftY, pad);
		const bool held[4] = { Input::IsGamepadButtonPressed(GamepadButton::DpadUp, pad) || y < -0.6f, Input::IsGamepadButtonPressed(GamepadButton::DpadDown, pad) || y > 0.6f,
			Input::IsGamepadButtonPressed(GamepadButton::DpadLeft, pad) || x < -0.6f, Input::IsGamepadButtonPressed(GamepadButton::DpadRight, pad) || x > 0.6f };
		for (int i = 0; i < 4; ++i)
		{
			if (!held[i]) { m_NavHeld[i] = -1.0f; continue; }
			if (m_NavHeld[i] < 0.0f) { input.Navigation[i] = true; m_NavHeld[i] = 0.0f; continue; }
			m_NavHeld[i] += dt;
			if (m_NavHeld[i] > 0.45f) { input.Navigation[i] = true; m_NavHeld[i] = 0.45f - 0.12f; }   // repeats
		}
		input.Navigation[UI::FrameInput::NavActivate] = Input::IsGamepadButtonDown(GamepadButton::A, pad);
		input.Navigation[UI::FrameInput::NavCancel] = Input::IsGamepadButtonDown(GamepadButton::B, pad);
	}

	m_UIContext->BeginFrame(input);
	for (auto& layer : m_Layers)
	{
		layer->OnUI(*m_UIContext);
	}
	m_UIContext->EndFrame();

	m_UIRenderer->Render(m_UIContext->GetDrawList(), cmd);
}

bool TNgine::Application::IsUIUsingMouse() const
{
	return m_UIContext && m_UIContext->WantsMouse();
}

bool TNgine::Application::IsUIUsingKeyboard() const
{
	return m_UIContext && m_UIContext->WantsKeyboard();   // only while a text field is edited
}

void TNgine::Application::Close()
{
	m_Running = false;
}

float32 TNgine::Application::GetTime() const
{
	return static_cast<float32>(NowSeconds() - m_StartTime);
}

void TNgine::Application::OnFramebufferResize(uint32 width, uint32 height)
{
	if (width == 0 || height == 0)
	{
		return;
	}

	m_Device->OnResize(width, height);

	for (auto& layer : m_Layers)
	{
		layer->OnResize(width, height);
	}
}

void TNgine::Application::UpdateTitle(float32 dt)
{
	++m_FrameCounter;
	m_TitleTimer += dt;

	if (m_TitleTimer < 0.5f)
	{
		return;
	}

	m_FPS = static_cast<float32>(m_FrameCounter) / m_TitleTimer;
	m_FrameCounter = 0;
	m_TitleTimer = 0.0f;

	const std::string title = m_Specification.Name + " | " + ToString(m_Device->GetBackend()) + " | " + m_Device->GetAdapterInfo().Name
		+ " | Quality: " + ToString(m_Quality.Level) + (m_Specification.Quality == QualityLevel::Auto ? " (auto)" : "")
		+ " | " + std::to_string(static_cast<int>(m_FPS + 0.5f)) + " FPS";
	m_Window->SetTitle(title.c_str());
}

void TNgine::Application::Shutdown()
{
	if (m_Device)
	{
		m_Device->WaitIdle();
	}

	// GPU resources owned by layers must die before the device.
	for (auto it = m_Layers.rbegin(); it != m_Layers.rend(); ++it)
	{
		if (IsValid())
		{
			(*it)->OnDetach();
		}
	}
	m_Layers.clear();
	m_OverlayInsertIndex = 0;

	auto& watcher = FileSystem::FileWatcher::Instance();
	watcher.Stop();
	if (m_FileWatcherSubscription)
	{
		watcher.Unsubscribe(m_FileWatcherSubscription);
		m_FileWatcherSubscription = 0;
	}

	m_UIRenderer.reset();
	m_UIContext.reset();
	m_UIFont.reset();
	m_Audio.reset();   // after the layers: their voices are gone

	m_ShaderLibrary.reset();
	m_Device.reset();
	m_Window.reset();

	JobSystem::Wait();
	JobSystem::Shutdown();
}
