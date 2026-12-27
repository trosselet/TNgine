#ifndef APPLICATION_H__INCLUDED
#define APPLICATION_H__INCLUDED

#include <memory>
#include <string>
#include <vector>

#include <Audio/AudioEngine.h>
#include <Core/include.h>
#include <Platform/Window/IWindow.h>
#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>
#include <Scene/RenderQuality.h>

#include "Layer.h"

namespace TNgine
{

	namespace UI
	{
		class Context;
		class Font;
		class UIRenderer;
	}

	struct ApplicationSpecification
	{
		std::string Name = "TNgine Application";

		WindowCreateInfo Window;

		// Auto = best for the platform (D3D12 on Windows when available, else Vulkan, ...).
		// Overridable on the command line: --vulkan / --d3d12 / --opengl
		Backend GraphicsAPI = Backend::Auto;

		bool VSync = true;

		// How much the 3D picture may cost (Scene/RenderQuality.h). Auto: by the graphics card.
		// On the command line: --quality=low, --render-scale=0.6
		QualityLevel Quality = QualityLevel::Auto;
		float32 RenderScale = 0.0f;   // 0: the quality level's own

#if defined(TNGINE_DEBUG)
		bool EnableValidation = true;
#else
		bool EnableValidation = false;
#endif

		// Watch content directories and recompile shaders when they change.
#if defined(TNGINE_ENABLE_HOT_RELOAD)
		bool EnableHotReload = true;
#else
		bool EnableHotReload = false;
#endif

		// Engine UI: build widgets from any Layer::OnUI(UI::Context&).
		bool EnableEngineUI = true;
		// Sound output (Audio/AudioEngine.h). Off: GetAudio() still works, silently.
		bool EnableAudio = true;


		// Worker threads for the JobSystem (0 = hardware threads - 1).
		uint32 WorkerThreads = 0;

		std::vector<std::string> CommandLineArgs;
	};

	// Owns the engine subsystems and runs the main loop.
	// Derive from it, push layers in the constructor, and implement CreateApplication():
	//
	//   class MyGame : public TNgine::Application {
	//   public:
	//       MyGame(const ApplicationSpecification& spec) : Application(spec) { PushLayer<GameLayer>(); }
	//   };
	//   TNgine::Application* TNgine::CreateApplication(int argc, char** argv) { ... return new MyGame(spec); }
	class Application
	{
	public:
		explicit Application(const ApplicationSpecification& spec);
		virtual ~Application();

		Application(const Application&) = delete;
		Application& operator=(const Application&) = delete;

		void Run();
		void Close();

		template<typename T, typename... Args>
		T* PushLayer(Args&&... args)
		{
			static_assert(std::is_base_of_v<Layer, T>, "T must derive from Layer");
			auto layer = std::make_unique<T>(std::forward<Args>(args)...);
			T* raw = layer.get();
			PushLayerInternal(std::move(layer), false);
			return raw;
		}

		template<typename T, typename... Args>
		T* PushOverlay(Args&&... args)
		{
			static_assert(std::is_base_of_v<Layer, T>, "T must derive from Layer");
			auto layer = std::make_unique<T>(std::forward<Args>(args)...);
			T* raw = layer.get();
			PushLayerInternal(std::move(layer), true);
			return raw;
		}

		void PopLayer(Layer* layer);

		static Application& Get() { return *s_Instance; }

		IWindow& GetWindow() { return *m_Window; }
		RHIDevice& GetDevice() { return *m_Device; }
		ShaderLibrary& GetShaderLibrary() { return *m_ShaderLibrary; }
		EventBus& GetEventBus() { return m_EventBus; }
		AudioEngine& GetAudio() { return *m_Audio; }
		// What the scenes are drawn with (never Auto): give it to SceneRenderSettings with Apply().
		const RenderQuality& GetRenderQuality() const { return m_Quality; }

		// nullptr when ApplicationSpecification::EnableEngineUI is false.
		UI::Context* GetUI() { return m_UIContext.get(); }
		UI::UIRenderer* GetUIRenderer() { return m_UIRenderer.get(); }

		// True when the engine UI uses the mouse / keyboard: skip gameplay input.
		bool IsUIUsingMouse() const;
		bool IsUIUsingKeyboard() const;
		const ApplicationSpecification& GetSpecification() const { return m_Specification; }

		float32 GetTime() const;          // seconds since start
		float32 GetFPS() const { return m_FPS; }

		bool IsValid() const { return m_Device != nullptr; }

	private:
		float m_NavHeld[4] = { -1.0f, -1.0f, -1.0f, -1.0f };   // how long each menu direction is held (gamepad)
		bool Init();
		void ReportStartupFailure() const;
		void Shutdown();
		void MountContent();
		void PushLayerInternal(std::unique_ptr<Layer> layer, bool overlay);
		void OnFramebufferResize(uint32 width, uint32 height);
		void RenderEngineUI(RHICommandList& cmd, float32 dt);
		void UpdateTitle(float32 dt);

	private:
		ApplicationSpecification m_Specification;
		RenderQuality m_Quality;

		EventBus m_EventBus;
		std::unique_ptr<IWindow> m_Window;
		Scope<RHIDevice> m_Device;
		std::unique_ptr<ShaderLibrary> m_ShaderLibrary;
		std::unique_ptr<AudioEngine> m_Audio;

		std::vector<std::unique_ptr<Layer>> m_Layers;
		uint32 m_OverlayInsertIndex = 0;

		std::unique_ptr<UI::Font> m_UIFont;
		std::unique_ptr<UI::Context> m_UIContext;
		std::unique_ptr<UI::UIRenderer> m_UIRenderer;

		// Keyboard input collected from the event bus for the engine UI (this frame).
		std::vector<KeyPressedEvent> m_PendingUIKeys;
		std::vector<uint32> m_PendingUIChars;

		bool m_Running = false;
		uint64 m_FileWatcherSubscription = 0;
		std::vector<uint64> m_EventSubscriptions;

		float64 m_StartTime = 0.0;
		float32 m_FPS = 0.0f;
		float32 m_TitleTimer = 0.0f;
		uint32 m_FrameCounter = 0;

		static Application* s_Instance;
	};

	// Implemented by the game.
	Application* CreateApplication(int argc, char** argv);
}

#endif // APPLICATION_H__INCLUDED
