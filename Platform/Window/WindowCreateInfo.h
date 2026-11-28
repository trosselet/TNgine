#ifndef WINDOW_CREATE_INFO_H__INCLUDED
#define WINDOW_CREATE_INFO_H__INCLUDED

#include <string>
#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	enum class WindowMode
	{
		Windowed,
		Borderless,
		Fullscreen
	};

	// Which kind of graphics context the window must be created for.
	// Vulkan / D3D12 / Metal need no context (ClientAPI::None); OpenGL does.
	enum class WindowClientAPI
	{
		None,
		OpenGL
	};

	struct WindowCreateInfo
	{
		std::string Title = "TNgine";
		uint32 Width = 1280;
		uint32 Height = 720;
		WindowMode Mode = WindowMode::Windowed;
		WindowClientAPI ClientAPI = WindowClientAPI::None;
		bool Resizable = true;
		bool Maximized = false;
		uint32 MonitorIndex = 0;
		// OpenGL only: requested context version.
		int32 GLMajor = 4;
		int32 GLMinor = 1;
	};
}

#endif // !WINDOW_CREATE_INFO_H__INCLUDED
