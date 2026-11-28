#ifndef IMGUI_LAYER_H__INCLUDED
#define IMGUI_LAYER_H__INCLUDED

#include <memory>
#include <string>

#include "Layer.h"

namespace TNgine
{
	namespace UI
	{
		class ImGuiPlatform;
		class ImGuiRenderer;
	}

	// Overlay owning the Dear ImGui context. The Application drives it:
	//   Begin() -> every layer's OnUIRender() -> End(cmd)
	// so any layer can call ImGui:: functions from OnUIRender().
	class ImGuiLayer final : public Layer
	{
	public:
		ImGuiLayer();
		~ImGuiLayer() override;

		void OnAttach() override;
		void OnDetach() override;

		void Begin(float32 deltaTime);
		void End(RHICommandList& cmd);

		// True when ImGui uses the input: gameplay should then ignore it.
		bool WantsMouse() const;
		bool WantsKeyboard() const;
		// True only while an ImGui text field is being edited.
		bool WantsTextInput() const;

		// Full-window dockspace whose centre stays transparent (scene visible behind panels).
		void SetDockspaceEnabled(bool enabled) { m_Dockspace = enabled; }

	private:
		void ApplyStyle(float32 scale);

	private:
		std::unique_ptr<UI::ImGuiPlatform> m_Platform;
		std::unique_ptr<UI::ImGuiRenderer> m_Renderer;
		std::string m_IniPath;
		bool m_Dockspace = true;
		bool m_FrameStarted = false;
	};
}

#endif // !IMGUI_LAYER_H__INCLUDED
