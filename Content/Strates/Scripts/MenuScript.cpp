#include "MenuScript.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "Ui/Backdrop.h"
#include "Ui/Look.h"
#include "WorldScript.h"

using namespace TNgine;
using namespace Strates;
using Craft::Chalk, Craft::Ink, Craft::Tone;

namespace
{
	std::string When(int days) { return days == 0 ? "played today" : days == 1 ? "played yesterday" : std::format("played {} days ago", days); }

	// A line of the options: what it is, then what sets it.
	void BeginLine(UI::Context& ui, const char* name)
	{
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.CrossAlign = UI::Align::Center;
		row.Height = UI::Size::Fixed(27.0f);
		ui.BeginBox(name, row);
		UI::BoxStyle label;
		label.Width = UI::Size::Fixed(150.0f);
		ui.BeginBox("nom", label);
		ui.Text(name, 16.0f, Ink());
		ui.EndBox();
	}

	bool Amount(UI::Context& ui, const char* name, int& value, int count, int least, const std::string& told)
	{
		ui.PushID(name);   // each line its own beds, or they would all answer together
		BeginLine(ui, name);
		const bool changed = Craft::Beds(ui, "lits", value, count, least);
		ui.Text("   " + told, 16.0f, Craft::Faded());
		ui.EndBox();
		ui.PopID();
		return changed;
	}

	bool Choice(UI::Context& ui, const char* name, bool& value)
	{
		ui.PushID(name);
		BeginLine(ui, name);
		const bool clicked = Craft::Button(ui, "choix", value ? "Yes" : "No", true, 64.0f, value ? Tone::Main : Tone::Plain, 27.0f);
		if (clicked) value = !value;
		ui.EndBox();
		ui.PopID();
		return clicked;
	}
}

void MenuScript::OnCreate()
{
	if (const GameServices* services = Services(); services && services->Options.World.empty()) Show(Screen::Title);
}

void MenuScript::Show(Screen screen)
{
	if (screen == Screen::Options || screen == Screen::Keys) m_From = m_Screen;
	m_Closing = screen == Screen::None && m_Screen != Screen::None;
	m_Screen = screen;
	m_Fresh = true;
	if (screen == Screen::Title || screen == Screen::Worlds) m_Worlds = WorldList(Services()->Platform->SaveFolder()).All();
	if (screen == Screen::Create) m_Name = m_Seed = std::string();
	m_Typing = screen == Screen::Create;
}

void MenuScript::Back()
{
	switch (m_Screen)
	{
	case Screen::Pause: Show(Screen::None); break;
	case Screen::Options:
		Services()->Likes.Save(Services()->Platform->SettingsFile());
		[[fallthrough]];
	case Screen::Keys: Show(m_From); break;
	case Screen::Worlds: Show(Screen::Title); break;
	case Screen::Create: Show(m_Worlds.empty() ? Screen::Title : Screen::Worlds); break;
	case Screen::Remove: Show(Screen::Worlds); break;
	case Screen::None: case Screen::Title: case Screen::Opening: break;
	}
}

void MenuScript::Enter(const std::string& world, std::uint32_t seed)
{
	GetScript<WorldScript>(Find("Monde"))->Open(world, seed);
	m_Name = world;
	Show(Screen::Opening);
}

void MenuScript::Like(const Settings& settings)
{
	GameServices& services = *Services();
	if (settings.ViewDistance != services.Likes.ViewDistance)
		if (GameSession* session = Session()) session->SetViewDistance(settings.ViewDistance);
	services.Likes = settings;
	services.Platform->Apply(settings);
}

void MenuScript::OnUpdate(float dt)
{
	if (!Services()) return;
	m_Time += dt;
	m_Closing = false;
	if (m_Screen == Screen::Opening && !GetScript<WorldScript>(Find("Monde"))->IsOpening()) Show(Screen::None);
	if (std::exchange(m_Fresh, false) || !IsOpen()) return;
	if (Services()->Platform->IsCursorCaptured()) Services()->Platform->CaptureCursor(false);
	if (KeyDown(Key::Escape)) Back();
}

void MenuScript::OnGUI(UI::Context& ui)
{
	if (!Services()) return;
	Craft::Dress(ui);
	if (m_Screen == Screen::None) return;
	const glm::vec2 view = Services()->Platform->ViewSize();
	if (Session()) Craft::Veil(ui, "voile", view.x, view.y, Craft::Dark(0.50f));
	else Craft::Backdrop(ui, view.x, view.y, m_Time);

	switch (m_Screen)
	{
	case Screen::None: break;
	case Screen::Title: Title(ui); break;
	case Screen::Worlds: Worlds(ui); break;
	case Screen::Create: Create(ui); break;
	case Screen::Remove: Remove(ui); break;
	case Screen::Options: Options(ui); break;
	case Screen::Keys: Keys(ui); break;
	case Screen::Pause: Paused(ui); break;
	case Screen::Opening:
		Craft::BeginSheet(ui, "ouverture", m_Name, 300.0f, true);
		ui.Text("Opening the world...", 17.0f, Ink());
		Craft::EndSheet(ui);
		break;
	}
}

void MenuScript::Title(UI::Context& ui)
{
	UI::BoxStyle column = Craft::Pinned(0.0f, 0.5f);
	column.Offset = { 44.0f, -6.0f };
	column.Gap = 7.0f;
	ui.BeginBox("titre", column);
	Craft::Say(ui, "Strates", 80.0f, Chalk());
	int bed = 0;
	for (const auto& [wide, color] : { std::pair{ 262.0f, Craft::Coral() }, { 236.0f, Craft::Sand() }, { 250.0f, Craft::Teal() } })
	{
		UI::BoxStyle line = Craft::Block(wide, 5.0f, color);
		ui.PushID(bed++);
		Craft::Fill(ui, "lit", line);
		ui.PopID();
	}
	ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(8.0f));
	constexpr float kWide = 236.0f, kHigh = 38.0f;
	if (!m_Worlds.empty())
	{
		if (Craft::Button(ui, "continuer", std::format("Continue: {}", m_Worlds.front().Name), true, kWide, Tone::Main, kHigh)) Enter(m_Worlds.front().Name);
		else if (Craft::Button(ui, "mondes", "Worlds", true, kWide, Tone::Plain, kHigh)) Show(Screen::Worlds);
	}
	else if (Craft::Button(ui, "creer", "Create a world", true, kWide, Tone::Main, kHigh)) Show(Screen::Create);
	if (Craft::Button(ui, "options", "Options", true, kWide, Tone::Plain, kHigh)) Show(Screen::Options);
	if (Craft::Button(ui, "touches", "Keys", true, kWide, Tone::Plain, kHigh)) Show(Screen::Keys);
	if (Craft::Button(ui, "quitter", "Quit", true, kWide, Tone::Plain, kHigh)) Services()->Platform->Quit();
	ui.EndBox();
}

void MenuScript::Worlds(UI::Context& ui)
{
	constexpr int kPerPage = 5;
	constexpr float kWide = 460.0f;
	const int pages = std::max(1, (int(m_Worlds.size()) + kPerPage - 1) / kPerPage);
	m_Page = std::clamp(m_Page, 0, pages - 1);
	std::string chosen, doomed;
	Craft::BeginSheet(ui, "mondes", "Worlds", kWide, true);
	for (int i = m_Page * kPerPage; i < std::min(int(m_Worlds.size()), (m_Page + 1) * kPerPage); ++i)
	{
		const WorldList::World& world = m_Worlds[std::size_t(i)];
		ui.PushID(i);
		ui.BeginRow(8.0f);
		const bool over = ui.PeekInteraction("monde").Hovered;
		UI::BoxStyle card;
		card.Width = UI::Size::Fixed(kWide - 98.0f);
		card.Height = UI::Size::Fixed(46.0f);
		card.Pad = UI::Padding::XY(12.0f, 5.0f);
		card.Gap = 1.0f;
		card.Background = over ? UI::Color::Hex(0xF8F0DC) : Craft::Shade();
		card.BorderWidth = 2.0f;
		card.BorderColor = over ? Craft::Coral() : Craft::Crease();
		if (ui.BeginButtonBox("monde", card).Clicked) chosen = world.Name;
		ui.Text(world.Name, 17.0f, Ink());
		ui.Text(std::format("Day {}, {}", world.Day, When(world.DaysAgo)), 13.0f, Craft::Faded());
		ui.EndBox();
		if (Craft::Button(ui, "supprimer", "Delete", true, 90.0f, Tone::Danger, 46.0f)) doomed = world.Name;
		ui.EndRow();
		ui.PopID();
	}
	if (m_Worlds.empty()) ui.Text("No world yet.", 17.0f, Craft::Faded());
	if (pages > 1)
	{
		ui.BeginRow(10.0f);
		if (Craft::Button(ui, "avant", "<", m_Page > 0, 46.0f, Tone::Plain, 30.0f)) --m_Page;
		ui.Text(std::format("{} / {}", m_Page + 1, pages), 16.0f, Ink());
		if (Craft::Button(ui, "apres", ">", m_Page + 1 < pages, 46.0f, Tone::Plain, 30.0f)) ++m_Page;
		ui.EndRow();
	}
	ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(1.0f));
	ui.BeginRow(10.0f);
	const bool fresh = Craft::Button(ui, "creer", "Create a new world", true, 300.0f), back = Craft::Button(ui, "retour", "Back", true, 120.0f, Tone::Plain);
	ui.EndRow();
	Craft::EndSheet(ui);

	if (!chosen.empty()) Enter(chosen);
	else if (!doomed.empty()) { m_Doomed = doomed; Show(Screen::Remove); }
	else if (fresh) Show(Screen::Create);
	else if (back) Back();
}

void MenuScript::Create(UI::Context& ui)
{
	const WorldList worlds(Services()->Platform->SaveFolder());
	Craft::BeginSheet(ui, "creation", "A new world", 380.0f, true);
	UI::InputTextOptions field;
	field.Width = UI::Size::Fixed(380.0f);
	field.MaxLength = 28;
	field.Placeholder = "New world";
	ui.Text("Name", 16.0f, Ink());
	if (std::exchange(m_Typing, false)) ui.SetKeyboardFocus("##nom");   // one can type at once
	ui.InputText("##nom", m_Name, field);
	bool ready = ui.IsLastItemSubmitted();
	const std::string name = worlds.Fresh(m_Name);
	if (!m_Name.empty() && name != m_Name) ui.Text(std::format("It will be called \"{}\".", name), 14.0f, Craft::Faded());
	ui.Text("Seed", 16.0f, Ink());
	field.Placeholder = "Any word or number; nothing: a surprise";
	ui.InputText("##graine", m_Seed, field);
	ready = ready || ui.IsLastItemSubmitted();
	ui.Text("The same seed always makes the same land.", 14.0f, Craft::Faded());
	ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(6.0f));
	ui.BeginRow(10.0f);
	ready = Craft::Button(ui, "creer", "Create", true, 250.0f) || ready;
	const bool back = Craft::Button(ui, "retour", "Back", true, 120.0f, Tone::Plain);
	ui.EndRow();
	Craft::EndSheet(ui);
	if (ready) Enter(name, WorldList::SeedOf(m_Seed));
	else if (back) Back();
}

void MenuScript::Remove(UI::Context& ui)
{
	Craft::BeginSheet(ui, "suppression", "Delete a world", 400.0f, true);
	ui.Text(std::format("Delete \"{}\"?", m_Doomed), 19.0f, Ink());
	ui.Text("It leaves this list. Its folder is kept, in \"Deleted worlds\"", 14.0f, Craft::Faded());
	ui.Text("beside the game, should you change your mind.", 14.0f, Craft::Faded());
	ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(6.0f));
	ui.BeginRow(10.0f);
	const bool sure = Craft::Button(ui, "supprimer", "Delete", true, 190.0f, Tone::Danger), back = Craft::Button(ui, "garder", "Keep it", true, 190.0f, Tone::Plain);
	ui.EndRow();
	Craft::EndSheet(ui);
	if (sure && !WorldList(Services()->Platform->SaveFolder()).Remove(m_Doomed)) LogError("the world \"{}\" could not be moved", m_Doomed);
	if (sure || back) Show(Screen::Worlds);
}

void MenuScript::Options(UI::Context& ui)
{
	Settings now = Services()->Likes;
	Craft::BeginSheet(ui, "options", "Options", 440.0f, true);
	int view = now.ViewDistance - Settings::kNearest + 1, field = int(std::lround((now.FieldOfView - 45.0f) / 5.0f)), mouse = int(std::lround(now.MouseSpeed * 5.0f)), volume = int(std::lround(now.Volume * 10.0f));
	if (Amount(ui, "View distance", view, Settings::kFarthest - Settings::kNearest + 1, 1, std::format("{} blocks", now.ViewDistance * kSectionSize))) now.ViewDistance = view + Settings::kNearest - 1;
	if (Amount(ui, "Field of view", field, 11, 1, std::format("{:.0f}", now.FieldOfView))) now.FieldOfView = 45.0f + 5.0f * float(field);
	if (Amount(ui, "Mouse speed", mouse, 12, 1, std::format("{:.0f}%", now.MouseSpeed * 100.0f))) now.MouseSpeed = float(mouse) / 5.0f;
	if (Amount(ui, "Sound", volume, 10, 0, std::format("{:.0f}%", now.Volume * 100.0f))) now.Volume = float(volume) / 10.0f;
	Choice(ui, "Inverted mouse", now.TurnedMouse);
	Choice(ui, "Full screen", now.FullScreen);
	Choice(ui, "Vertical sync", now.WaitsForScreen);
	Choice(ui, "Show the fps", now.ShowsFps);
	Choice(ui, "Name what you look at", now.NamesBlocks);
	Choice(ui, "Tips", now.GivesTips);
	Choice(ui, "Small map in the corner", now.ShowsMap);
	const bool far = now.ViewDistance > 6;   // always a line here: nothing moves under the mouse
	ui.Text(far ? "Far views ask a lot of the computer: watch the frame rate." : "Changes show at once.", 14.0f, far ? Craft::Coral() : Craft::Faded());
	ui.Spacer(UI::Size::Fixed(1.0f), UI::Size::Fixed(6.0f));
	ui.BeginRow(10.0f);
	const bool done = Craft::Button(ui, "fini", "Done", true, 250.0f);
	if (Craft::Button(ui, "usuelles", "Back to normal", true, 180.0f, Tone::Plain)) now = Settings{};
	ui.EndRow();
	Craft::EndSheet(ui);
	if (now != Services()->Likes) Like(now);
	if (done) Back();
}

void MenuScript::Keys(UI::Context& ui)
{
	static constexpr std::pair<const char*, const char*> kKeys[] = {
		{ "W A S D  or  Z Q S D", "Walk" }, { "Space", "Jump, swim up; in the air: open the wing" }, { "Shift", "Run. In the bag: what a thing is good for" }, { "Ctrl", "Crouch: no falling off edges. Go down: in water, flying" },
		{ "Left button", "Break, strike" }, { "Right button", "Place, use, eat, open, raise the shield" }, { "Wheel  or  1 to 8", "What is in the hand" }, { "Middle button", "Take in hand the block you look at" }, { "R", "Take the best tool or weapon in hand" }, { "E  or  Tab", "Bag and crafting" },
		{ "K", "Talents" }, { "J", "Journal: what to do next" }, { "G", "Guide: how to get and use each thing" }, { "M", "Map: a click puts a mark" }, { "N", "Small map, shown or not" }, { "L", "Shows where creatures can come" }, { "F", "Fly" }, { "F5", "Seen from behind, from the front" }, { "F3", "Details" }, { "Esc", "Pause" } };
	Craft::BeginSheet(ui, "touches", "Keys", 470.0f, true);
	ui.BeginColumn(0.0f);
	for (const auto& [key, does] : kKeys)
	{
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Height = UI::Size::Fixed(21.0f);
		ui.BeginBox(key, row);
		UI::BoxStyle left;
		left.Width = UI::Size::Fixed(165.0f);
		ui.BeginBox("touche", left);
		ui.Text(key, 15.0f, Craft::Coral());
		ui.EndBox();
		ui.Text(does, 15.0f, Ink());
		ui.EndBox();
	}
	ui.EndColumn();
	if (Craft::Button(ui, "retour", "Back", true, 180.0f)) Back();
	Craft::EndSheet(ui);
}

void MenuScript::Paused(UI::Context& ui)
{
	constexpr float kWide = 230.0f, kHigh = 38.0f;
	Craft::BeginSheet(ui, "pause", "Pause", kWide, true);
	const bool resume = Craft::Button(ui, "reprendre", "Keep playing", true, kWide, Tone::Main, kHigh);
	const bool options = Craft::Button(ui, "options", "Options", true, kWide, Tone::Plain, kHigh), keys = Craft::Button(ui, "touches", "Keys", true, kWide, Tone::Plain, kHigh);
	const bool leave = Craft::Button(ui, "menu", "Save, back to the menu", true, kWide, Tone::Plain, kHigh);
	Craft::EndSheet(ui);
	if (resume) Back();
	else if (options) Show(Screen::Options);
	else if (keys) Show(Screen::Keys);
	else if (leave)
	{
		GetScript<WorldScript>(Find("Monde"))->Close();
		Show(Screen::Title);
	}
}

TNGINE_SCRIPT(MenuScript)
