#ifndef INPUT_H__INCLUDED
#define INPUT_H__INCLUDED

#include <functional>

#include <Core/PrimitivesTypes.h>
#include "KeyCode.h"

namespace TNgine
{
	// Polled input state. Fed by the window backend, read by gameplay code.
	// Call Update() once at the end of every frame.
	class Input
	{
	public:
		static constexpr int32 MaxKeys = 512;
		static constexpr int32 MaxMouseButtons = 8;

	public:
		// True while the key is held.
		static bool IsKeyPressed(Key key);
		// True only on the frame the key went down.
		static bool IsKeyDown(Key key);
		// True only on the frame the key was released.
		static bool IsKeyReleased(Key key);

		static bool IsMouseButtonPressed(MouseButton button);
		static bool IsMouseButtonDown(MouseButton button);
		static bool IsMouseButtonReleased(MouseButton button);

		static float32 GetMouseX();
		static float32 GetMouseY();
		static float32 GetMouseDeltaX();
		static float32 GetMouseDeltaY();
		static float32 GetScrollDelta();

		// Keys are physical positions (named after the US layout): W A S D are the same four
		// keys on any keyboard, which is what movement wants. Shortcuts want the *letter*
		// printed on the key instead: on an AZERTY keyboard Ctrl+Z is the key named W here.
		//   if (ctrl && Input::IsLetterDown('z')) Undo();
		static Key LetterKey(char letter);          // the key that types `letter` on the current layout
		static bool IsLetterPressed(char letter) { return IsKeyPressed(LetterKey(letter)); }
		static bool IsLetterDown(char letter) { return IsKeyDown(LetterKey(letter)); }
		// Backend side: which letter a key types on the current layout (0 if none).
		static void SetLayoutQuery(std::function<char(Key)> query);

		// --- Backend side ---
		static void SetKey(Key key, bool pressed);
		static void SetMouseButton(MouseButton button, bool pressed);
		static void SetMousePosition(float32 x, float32 y);
		static void AddScroll(float32 delta);

		static void Update();

	private:
		static bool s_CurrentKeys[MaxKeys];
		static bool s_PreviousKeys[MaxKeys];

		static bool s_CurrentMouse[MaxMouseButtons];
		static bool s_PreviousMouse[MaxMouseButtons];

		static float32 s_MouseX, s_MouseY;
		static float32 s_PrevMouseX, s_PrevMouseY;
		static float32 s_Scroll;

		static std::function<char(Key)> s_LayoutQuery;
		static Key s_LetterKeys[26];
		static uint32 s_LayoutFrames;
		static void RefreshLayout();
	};
}

#endif // !INPUT_H__INCLUDED
