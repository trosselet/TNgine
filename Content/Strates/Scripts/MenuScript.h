#pragma once

#include <string>
#include <vector>

#include <Game/Session/WorldList.h>

#include "StratesScript.h"

// Everything outside of playing: the main menu, the worlds, the options, the pause.
class MenuScript final : public StratesScript
{
public:
	void OnCreate() override;
	void OnUpdate(float dt) override;
	void OnGUI(TNgine::UI::Context& ui) override;

	// Still open during the frame it closes: the key that closed it is not for the game.
	bool IsOpen() const { return m_Screen != Screen::None || m_Closing; }
	void Pause() { Show(Screen::Pause); }

private:
	enum class Screen { None, Title, Worlds, Create, Remove, Options, Keys, Pause, Opening };

	void Show(Screen screen);
	void Back();
	void Enter(const std::string& world, std::uint32_t seed = 0);
	void Like(const Strates::Settings& settings);   // new settings, at once

	void Title(TNgine::UI::Context& ui);
	void Worlds(TNgine::UI::Context& ui);
	void Create(TNgine::UI::Context& ui);
	void Remove(TNgine::UI::Context& ui);
	void Options(TNgine::UI::Context& ui);
	void Keys(TNgine::UI::Context& ui);
	void Paused(TNgine::UI::Context& ui);

	Screen m_Screen = Screen::None, m_From = Screen::Title;   // m_From: where the options and the keys go back to
	bool m_Closing = false;
	bool m_Typing = false;  // the name is to receive the keyboard
	bool m_Fresh = false;   // shown during this frame: the key that opened it does not close it
	std::vector<Strates::WorldList::World> m_Worlds;
	int m_Page = 0;
	std::string m_Name, m_Seed, m_Doomed;
	float m_Time = 0.0f;
};
