#ifndef GLFW_WINDOW_H__INCLUDED
#define GLFW_WINDOW_H__INCLUDED

#include "../IWindow.h"

struct GLFWwindow;

namespace TNgine
{
	class GLFWWindow final : public IWindow
	{
	public:
		explicit GLFWWindow(EventBus& eventBus);
		~GLFWWindow() override;

		bool	Create(const WindowCreateInfo& info) override;
		bool	Destroy() override;
		void	PollEvents() override;
		void	WaitEvents() override;

		bool	Resize(uint32 width, uint32 height) override;
		bool	SetTitle(const char* title) override;
		bool	SetVideoMode(WindowMode mode) override;
		bool	Maximize() override;
		bool	Minimize() override;
		bool	ShouldClose() const override;
		void	RequestClose() override;

		uint32	GetWidth() const override { return m_Width; }
		uint32	GetHeight() const override { return m_Height; }
		void	GetFramebufferSize(uint32& width, uint32& height) const override;
		bool	IsMinimized() const override;
		WindowMode GetVideoMode() const override { return m_WindowMode; }

		void*	GetNativeWindow() const override;
		NativeWindowHandles GetNativeHandles() const override;

		void	SetCursorShape(CursorShape shape) override;
		const char* GetClipboardText() override;
		void	SetClipboardText(const char* text) override;
		float32	GetContentScale() const override;

		std::vector<const char*> GetRequiredVulkanInstanceExtensions() const override;
		bool	CreateVulkanSurface(void* instance, void* outSurface) const override;

		void	MakeContextCurrent() override;
		void	SwapBuffers() override;
		void	SetSwapInterval(int32 interval) override;
		void*	GetGLProcAddressFunc() const override;

	private:
		static void ErrorCallback(int error, const char* description);
		static void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
		static void CharCallback(GLFWwindow* window, unsigned int codepoint);
		static void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
		static void CursorPosCallback(GLFWwindow* window, double x, double y);
		static void ScrollCallback(GLFWwindow* window, double x, double y);
		static void WindowCloseCallback(GLFWwindow* window);
		static void WindowSizeCallback(GLFWwindow* window, int width, int height);
		static void FramebufferSizeCallback(GLFWwindow* window, int width, int height);
		static void WindowFocusCallback(GLFWwindow* window, int focused);

	private:
		EventBus& m_EventBus;
		GLFWwindow* mp_Window = nullptr;

		WindowMode m_WindowMode = WindowMode::Windowed;
		WindowClientAPI m_ClientAPI = WindowClientAPI::None;

		uint32 m_Width = 0;
		uint32 m_Height = 0;

		int m_WindowPosX = 0;
		int m_WindowPosY = 0;
		int m_WindowedWidth = 0;
		int m_WindowedHeight = 0;

		// Standard cursors, created lazily (GLFWcursor*).
		void* m_Cursors[static_cast<int>(CursorShape::Hidden)] = {};
		CursorShape m_CursorShape = CursorShape::Arrow;
	};
}

#endif // !GLFW_WINDOW_H__INCLUDED
