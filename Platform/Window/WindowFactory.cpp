#include "WindowFactory.hpp"

#if defined(TNGINE_WINDOW_GLFW)
#include "GLFW/GLFWWindow.h"
#endif

std::unique_ptr<TNgine::IWindow> TNgine::WindowFactory::Create(EventBus& eventBus)
{
#if defined(TNGINE_WINDOW_GLFW)
	return std::make_unique<GLFWWindow>(eventBus);
#else
	#error "No window backend selected"
#endif
}
