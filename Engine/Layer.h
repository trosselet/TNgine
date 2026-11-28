#ifndef LAYER_H__INCLUDED
#define LAYER_H__INCLUDED

#include <string>

#include "Timestep.h"

namespace TNgine
{
	class RHICommandList;

	namespace UI
	{
		class Context;
	}

	// A slice of the application (game world, debug overlay, editor UI, ...).
	// Layers are updated in push order and rendered in push order; overlays always
	// come after regular layers, which is where a future editor/ImGui layer goes.
	class Layer
	{
	public:
		explicit Layer(std::string name = "Layer") : m_Name(std::move(name)) {}
		virtual ~Layer() = default;

		// Called once when pushed (RHI device and shader library are ready).
		virtual void OnAttach() {}
		virtual void OnDetach() {}

		// Game logic, once per frame.
		virtual void OnUpdate(Timestep /*dt*/) {}

		// Record GPU work into the frame's command list (only called when a frame is rendered).
		virtual void OnRender(RHICommandList& /*cmd*/) {}

		// Engine UI (game menus, HUD, tools): build widgets with `ui`. After OnRender.
		virtual void OnUI(UI::Context& /*ui*/) {}

		// Dear ImGui debug tools: call ImGui:: functions here. Drawn above the engine UI.
		virtual void OnUIRender() {}

		// Swapchain size changed (recreate size-dependent targets here).
		virtual void OnResize(uint32 /*width*/, uint32 /*height*/) {}

		const std::string& GetName() const { return m_Name; }

	protected:
		std::string m_Name;
	};
}

#endif // !LAYER_H__INCLUDED
