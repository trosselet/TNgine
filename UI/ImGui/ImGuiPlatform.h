#ifndef IMGUI_PLATFORM_H__INCLUDED
#define IMGUI_PLATFORM_H__INCLUDED

#include <string>
#include <vector>

#include <Core/include.h>
#include <Platform/Window/IWindow.h>

namespace TNgine::UI
{
	// Feeds Dear ImGui from the engine's own window abstraction and event bus
	// (no imgui_impl_glfw): works with any IWindow implementation, and the same
	// input path will drive the engine's native UI system later.
	class ImGuiPlatform
	{
	public:
		ImGuiPlatform(IWindow& window, EventBus& eventBus);
		~ImGuiPlatform();

		ImGuiPlatform(const ImGuiPlatform&) = delete;
		ImGuiPlatform& operator=(const ImGuiPlatform&) = delete;

		// Before ImGui::NewFrame(): display size, DPI, delta time, cursor.
		void NewFrame(float32 deltaTime);

	private:
		void UpdateModifiers();
		void UpdateCursor();

	private:
		IWindow& m_Window;
		EventBus& m_EventBus;

		uint64 m_KeyPressed = 0;
		uint64 m_KeyReleased = 0;
		uint64 m_KeyTyped = 0;
		uint64 m_MouseMoved = 0;
		uint64 m_MouseDown = 0;
		uint64 m_MouseUp = 0;
		uint64 m_MouseScrolled = 0;
		uint64 m_Focus = 0;

		std::string m_ClipboardCache;
	};
}

#endif // !IMGUI_PLATFORM_H__INCLUDED
