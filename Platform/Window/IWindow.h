#ifndef WINDOW_INTERFACE_H__INCLUDED
#define WINDOW_INTERFACE_H__INCLUDED

#include <vector>
#include <Core/include.h>
#include "WindowCreateInfo.h"

namespace TNgine
{
	// OS-level handles a graphics backend may need (D3D12 needs the HWND,
	// a native Vulkan surface path needs display/window, ...).
	struct NativeWindowHandles
	{
		void* Window = nullptr;   // HWND / X11 Window / NSWindow* / wl_surface*
		void* Display = nullptr;  // X11 Display* / wl_display* (Linux only)
	};

	enum class CursorShape
	{
		Arrow,
		TextInput,
		ResizeAll,
		ResizeNS,
		ResizeEW,
		ResizeNESW,
		ResizeNWSE,
		Hand,
		NotAllowed,
		Hidden
	};

	class IWindow
	{
	public:
		virtual ~IWindow() = default;

		virtual bool	Create(const WindowCreateInfo& info) = 0;
		virtual bool	Destroy() = 0;

		// Process pending OS events. WaitEvents() blocks until at least one arrives
		// (used while minimized to avoid burning CPU).
		virtual void	PollEvents() = 0;
		virtual void	WaitEvents() = 0;

		virtual bool	Resize(uint32 width, uint32 height) = 0;
		virtual bool	SetTitle(const char* title) = 0;
		virtual bool	SetVideoMode(WindowMode mode) = 0;
		virtual bool	Maximize() = 0;
		virtual bool	Minimize() = 0;
		virtual bool	ShouldClose() const = 0;
		virtual void	RequestClose() = 0;

		virtual uint32	GetWidth() const = 0;
		virtual uint32	GetHeight() const = 0;
		// Size in pixels of the drawable surface (HiDPI aware).
		virtual void	GetFramebufferSize(uint32& width, uint32& height) const = 0;
		virtual bool	IsMinimized() const = 0;
		virtual WindowMode GetVideoMode() const = 0;

		virtual void*	GetNativeWindow() const = 0;
		virtual NativeWindowHandles GetNativeHandles() const = 0;

		// --- UI support ---

		virtual void	SetCursorShape(CursorShape shape) = 0;
		// Returned string stays valid until the next call.
		virtual const char* GetClipboardText() = 0;
		virtual void	SetClipboardText(const char* text) = 0;
		// DPI scale to apply to UI sizes (1.0 on macOS, where the OS scales points itself).
		virtual float32	GetContentScale() const = 0;

		// --- Graphics API helpers (keep backends independent from the windowing library) ---

		// Vulkan: instance extensions required to present to this window.
		virtual std::vector<const char*> GetRequiredVulkanInstanceExtensions() const = 0;
		// Vulkan: creates a VkSurfaceKHR. `instance` is a VkInstance, `outSurface` a VkSurfaceKHR*.
		virtual bool	CreateVulkanSurface(void* instance, void* outSurface) const = 0;

		// OpenGL: make context current / swap / function loader.
		virtual void	MakeContextCurrent() = 0;
		virtual void	SwapBuffers() = 0;
		virtual void	SetSwapInterval(int32 interval) = 0;
		virtual void*	GetGLProcAddressFunc() const = 0;
	};
}

#endif // !WINDOW_INTERFACE_H__INCLUDED
