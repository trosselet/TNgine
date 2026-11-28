#ifndef WINDOW_FACTORY_H__INCLUDED
#define WINDOW_FACTORY_H__INCLUDED

#include <memory>
#include "IWindow.h"

namespace TNgine
{
	class WindowFactory
	{
	public:
		// Creates the window implementation selected at compile time
		// (GLFW today; SDL or native backends can be added here).
		static std::unique_ptr<IWindow> Create(EventBus& eventBus);
	};
}

#endif // !WINDOW_FACTORY_H__INCLUDED
