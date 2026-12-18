#include <ScriptAPI/Script.h>

using namespace TNgine;

// Escape (or the gamepad's Back / Select) pauses the game and shows a menu: go on, start the level
// again, or quit. The mouse, the keyboard (arrows, Tab, Enter) and the gamepad (D-pad, A) work in it.
class PauseMenu : public Script
{
public:
	std::string Title = "Paused";

	void OnGUI(UI::Context& ui) override
	{
		if (KeyDown(Key::Escape) || ActionDown("Pause"))
		{
			const bool open = !IsPaused();
			SetPaused(open);
			m_Opened = open;   // the keyboard or a pad opened it: their frame is on the first choice
		}
		if (!IsPaused()) return;

		UI::BoxStyle shade;
		shade.Floating = true;
		shade.Width = UI::Size::Percent(1.0f);   // (a floating box: of its parent, the whole game view)
		shade.Height = UI::Size::Percent(1.0f);
		shade.Anchor = { 0.5f, 0.5f };
		shade.Pivot = { 0.5f, 0.5f };
		shade.MainJustify = UI::Justify::Center;
		shade.CrossAlign = UI::Align::Center;
		shade.Background = UI::Color::Hex(0x05070B, 0.55f);
		ui.BeginBox("##pause_shade", shade);

		UI::BoxStyle panel;
		panel.Dir = UI::Direction::Column;
		panel.Width = UI::Size::Fixed(280.0f);
		panel.Pad = UI::Padding::All(20.0f);
		panel.Gap = 8.0f;
		panel.Radius = 10.0f;
		panel.Background = UI::Color::Hex(0x14171E, 0.96f);
		ui.BeginBox("##pause_menu", panel);
		ui.Text(Title, 26.0f, UI::Color::Hex(0xE8ECF4));
		ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(6.0f));
		if (m_Opened)
		{
			ui.SetNavigationFocus("Resume");
			m_Opened = false;
		}
		const UI::ButtonOptions button{ .Width = UI::Size::Grow(), .Height = 34.0f };
		if (ui.Button("Resume", { .Width = UI::Size::Grow(), .Primary = true, .Height = 34.0f })) SetPaused(false);
		if (ui.Button("Restart", button))
		{
			SetPaused(false);
			ReloadScene();
		}
		if (ui.Button("Quit", button)) Quit();
		ui.Text("Escape / Back: back to the game", 13.0f, UI::Color::Hex(0x8A93A6));
		ui.EndBox();
		ui.EndBox();
	}

private:
	bool m_Opened = false;
};

TNGINE_SCRIPT(PauseMenu)
