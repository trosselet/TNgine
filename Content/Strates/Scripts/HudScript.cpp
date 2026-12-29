#include <algorithm>
#include <array>
#include <optional>
#include <cmath>
#include <format>
#include <functional>
#include <map>
#include <span>
#include <unordered_map>

#include <Game/Progress/Guide.h>
#include <Game/Items/Repairs.h>
#include <Game/Items/Tempering.h>
#include <Game/Items/Rune.h>
#include <Game/Blocks/BlockKinds.h>
#include <Game/Player/Wardrobe.h>
#include <Game/Render/Sprites.h>

#include "MenuScript.h"
#include "PlayerScript.h"
#include <Game/Items/Facts.h>

#include "Ui/Look.h"
#include "WorldScript.h"

using namespace TNgine;
using namespace Strates;
using Craft::Chalk, Craft::Dark, Craft::Pinned, Craft::Say;

// The interface while one plays: the sight, the belt between the two piles of what one has left, the bag and
// all that opens beside it, the journal, the map.
class HudScript final : public StratesScript
{
public:
	void OnUpdate(float dt) override
	{
		GameSession* session = Session();
		if (!session) return;
		if (const int opened = GetScript<WorldScript>(Find("Monde"))->Opened(); opened != m_Of) Forget(opened);
		if (KeyDown(Key::F3)) m_Details = !m_Details;
		m_Fps += (1.0f / std::max(dt, 0.001f) - m_Fps) * 0.05f;

		const ItemStack& held = session->GetPlayer().Bag().Held();
		if (held.What != m_LastHeld) { m_LastHeld = held.What; m_NameTime = 1.8f; }
		m_NameTime = std::max(0.0f, m_NameTime - dt);
		m_NextList -= dt;
		m_NextNeeds -= dt;
	}

	void OnGUI(UI::Context& ui) override
	{
		GameSession* session = Session();
		if (!session || Services()->Options.Tour || m_Of < 0) return;
		if (const Entity menu = Find("Menu"); menu && GetScript<MenuScript>(menu)->IsOpen()) return;
		const Entity world = Find("Monde");
		if (GetScript<WorldScript>(world)->IsLoading())
		{
			// Every picture now: making one while playing would be felt.
			for (std::size_t id = 0; id < session->Items().Count(); ++id) Picture(session->Items().Get(ItemId(id)));
			Loading(ui);
			return;
		}

		PlayerScript* player = GetScript<PlayerScript>(Find("Joueur"));
		m_Under = 0.0f;
		session->Advice().On = Services()->Likes.GivesTips && !(player && (player->IsBagOpen() || player->IsMapOpen() || player->IsJournalOpen()));   // it waits for one to see it
		const bool guided = std::exchange(m_Guided, player && player->IsGuideOpen());
		if (m_Guided)
		{
			if (!guided && m_Pointed) Open(m_Pointed);   // what the mouse was on in the bag
			Help(ui, *session);
			player->SetTyping(ui.WantsKeyboard());
			Tidings(ui, *session);
			return;
		}
		m_Pointed = nullptr;
		if (player && player->IsTalentsOpen()) { player->SetTyping(false); Gifts(ui, *session); Tidings(ui, *session); return; }
		else if (player && player->IsBagOpen())
		{
			const glm::vec2 view = Services()->Platform->ViewSize();
			Craft::Veil(ui, "voile", view.x, view.y, Dark(0.35f));
			UI::BoxStyle table = Pinned(0.5f, 0.5f);
			table.Dir = UI::Direction::Row;
			table.Gap = 14.0f;
			ui.BeginBox("table", table);
			StorageNetwork* network = player->OpenStation() == Station::Network ? &session->NetworkAt(player->OpenedAt()) : nullptr;
			Inventory* shelf = player->OpenStation() == Station::Shelf || player->OpenStation() == Station::Trough ? &session->ShelfAt(player->OpenedAt()) : nullptr;
			std::function<void(int)> send;   // where a click in the bag puts a stack
			if (shelf) send = [&](int slot) { session->GetPlayer().Bag().Hand(slot, *shelf); };
			else if (network && network->HasCore() && !m_Making) send = [&](int slot) { network->Store(session->GetPlayer().Bag(), slot); m_NextList = 0.0f; };
			Bag(ui, *session, send);
			if (shelf) Shelf(ui, *session, *shelf, session->GetWorld().BlockAt(player->OpenedAt()).Name().c_str());
			else if (player->OpenStation() == Station::Errand) Talk(ui, *session);
			else if (player->OpenStation() == Station::Temper) Temper(ui, *session);
			else if (player->OpenStation() == Station::Mend) Mend(ui, *session, session->NetworkAt(player->OpenedAt()));
			else if (player->OpenStation() == Station::Note) Note(ui, *session, *player);
			else if (player->OpenStation() == Station::Way) Ways(ui, *session, *player);
			else if (network) Network(ui, *session, *network);
			else
			{
				const Station at = player->OpenStation();
				const bool reaches = at == Station::Press || at == Station::Hearth || at == Station::Still || at == Station::Pot;
				Workshop(ui, *session, at, reaches ? &session->NetworkAt(player->OpenedAt()) : nullptr);
			}
			ui.EndBox();
			player->SetTyping((network || player->OpenStation() == Station::Note || player->OpenStation() == Station::Way) && ui.WantsKeyboard());
		}
		else
		{
			m_Carried = -1;
			if (player) player->SetTyping(false);
			if (player && player->IsJournalOpen())   // alone: it takes the whole view
			{
				Goals(ui, *session, player->Chapter());
				Tidings(ui, *session);
				return;
			}
			m_NextList = 0.0f;
			m_Chosen = nullptr;
			if (session->LooksFrom() != Strates::Look::Front) Sight(ui, std::max(session->GetPlayer().BreakProgress(), session->GetPlayer().Drawn()));
			Hit(ui, *session);
			m_Writing = false;
			if (const BlockHit& target = session->GetPlayer().Target(); target.Hit) Read(ui, session->NoteAt(target.Block));
			Belt(ui, *session);
			if (!(player && player->IsMapOpen())) Looked(ui, *session);
			if (!(player && player->IsMapOpen())) Marks(ui, *session);
			if (player && player->IsMapOpen()) Map(ui, *session, player->MapZoom());
			else m_MapAway = { 0.0f, 0.0f };
		}
		if (!session->GetPlayer().Flying && !(player && player->IsBagOpen())) Blow(ui, session->GetPlayer().Health());
		const bool apart = !(player && (player->IsBagOpen() || player->IsMapOpen()));   // the corners are free
		if (apart) { Drunk(ui, *session); Duties(ui, *session); Around(ui, *session); Advice(ui, *session); }
		Fainted(ui, session->SinceFainted());
		Tidings(ui, *session);
		if (apart) Place(ui, *session);
	}

private:
	std::vector<std::vector<Reminders::Need>> m_Needs;   // of the recipes kept in view
	float m_NextNeeds = 0.0f;
	static constexpr std::uint32_t kLostColor = 0xFF4FD8;   // where a bag was left
	static constexpr float kSlot = 44.0f;
	static constexpr float kAround = 136.0f;   // the small map, with its frame
	MapPicture m_Around;
	glm::vec2 m_MapAway{ 0.0f }, m_DragFrom{ 0.0f };   // how far from the player the middle of the map is, in blocks
	float m_Dragged = 0.0f;
	std::map<std::array<int, 3>, std::optional<glm::ivec3>> m_Hamlets, m_Ruins;   // by realm and square
	static UI::Color Ink() { return Craft::Ink(); }
	static UI::Color Coral() { return Craft::Coral(); }

	// Another world was opened: nothing kept from the last one is good any more.
	void Forget(int opened)
	{
		m_Of = opened;
		m_Hamlets.clear();
		m_Ruins.clear();
		m_Pictures.clear();
		m_Drawings.clear();
		m_LastHeld = nullptr;
		m_Chosen = nullptr;
		m_Kept.clear();
		m_Needs.clear();
		m_Search.clear();
		m_Carried = -1;
		m_Writing = m_Making = false;
		m_Subject = m_Pointed = nullptr;
		m_Before.clear();
		m_Sought.clear();
		m_SoughtPage = 0;
	}

	// What is written about a thing one points at: its name, and what it is good for only while Shift is held.
	void Label(UI::Context& ui, const std::string& sheet) const
	{
		const bool all = KeyHeld(Key::LeftShift) || KeyHeld(Key::RightShift);
		ui.SetTooltip(all ? sheet : sheet.substr(0, sheet.find('\n')));
	}

	// What G tells about.
	void Point(UI::Context& ui, const Item& item) { if (ui.IsLastItemHovered()) m_Pointed = &item; }

	void Open(const Item* at)
	{
		if (m_Subject && m_Subject != at) m_Before.push_back(m_Subject);
		m_Subject = at;
		m_Way = m_UsedPage = 0;
	}

	// The guide: everything one can get on the left, what is known of one of them on the right.
	void Help(UI::Context& ui, GameSession& session)
	{
		constexpr int kAcross = 6, kPerPage = kAcross * 7;
		constexpr float kCell = 34.0f, kWide = kCell * kAcross + 3.0f * (kAcross - 1);
		const Guide& guide = session.Help();
		const glm::vec2 view = Services()->Platform->ViewSize();
		Craft::Veil(ui, "voile", view.x, view.y, Dark(0.35f));
		Craft::BeginSheet(ui, "guide", "Guide", 0.0f, true);
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Gap = 18.0f;
		row.CrossAlign = UI::Align::Start;
		ui.BeginBox("pages", row);

		UI::BoxStyle left;
		left.Width = UI::Size::Fixed(kWide);
		left.Height = UI::Size::Fixed(352.0f);
		left.Gap = 3.0f;
		ui.BeginBox("liste", left);
		UI::InputTextOptions options;
		options.Placeholder = "Search...";
		options.Width = UI::Size::Fixed(kWide);
		options.MaxLength = 24;
		if (ui.InputText("##guide", m_Sought, options)) m_SoughtPage = 0;
		const std::vector<const Item*> found = guide.Matching(m_Sought);
		if (!m_Subject && !found.empty()) m_Subject = found.front();
		const int pages = std::max(1, (int(found.size()) + kPerPage - 1) / kPerPage);
		m_SoughtPage = std::min(m_SoughtPage, pages - 1);
		const Item* next = nullptr;
		const std::size_t end = std::min(found.size(), std::size_t((m_SoughtPage + 1) * kPerPage));
		for (std::size_t i = std::size_t(m_SoughtPage * kPerPage); i < end; ++i)
		{
			if (i % kAcross == 0) ui.BeginRow(3.0f);
			if (Cell(ui, int(i % kPerPage) + 6000, *found[i], kCell, 0)) next = found[i];
			if (i % kAcross == kAcross - 1 || i + 1 == end) ui.EndRow();
		}
		if (found.empty()) ui.Text("Nothing is called that.", 13.0f, Craft::Faded());
		Pages(ui, m_SoughtPage, pages);
		ui.EndBox();

		UI::BoxStyle right;
		right.Width = UI::Size::Fixed(474.0f);
		right.Height = UI::Size::Fixed(352.0f);
		right.Gap = 5.0f;
		ui.BeginBox("sujet", right);
		if (m_Subject) if (const Item* asked = About(ui, guide.Of(*m_Subject), *m_Subject)) next = asked;
		ui.EndBox();
		ui.EndBox();
		ui.Text("Click any picture to read about it. G to close.", 13.0f, Craft::Faded());
		Craft::EndSheet(ui);
		if (next) Open(next);
	}

	// A picture one can click to read about it.
	bool Cell(UI::Context& ui, int id, const Item& item, float size, int count)
	{
		ui.PushID(id);
		const bool clicked = ui.BeginButtonBox("chose", Craft::Hollow(size, &item == m_Subject)).Clicked;
		ui.Image(Picture(item), { size - 10.0f, size - 10.0f });
		if (count > 1)
		{
			UI::BoxStyle badge = Pinned(1.0f, 1.0f);
			badge.Offset = { -2.0f, 0.0f };
			ui.BeginBox("compte", badge);
			ui.Text(std::format("{}", count), 14.0f, Ink());
			ui.EndBox();
		}
		ui.EndBox();
		Label(ui, Facts::Sheet({ &item, 1 }));
		ui.PopID();
		return clicked;
	}

	// What does the work: a tool or a table, or the hand when there is none.
	bool Maker(UI::Context& ui, int id, const Item* with, const char* bare, float size)
	{
		if (with) return Cell(ui, id, *with, size, 0);
		ui.PushID(id);
		ui.BeginButtonBox("main", Craft::Hollow(size, false));
		ui.Image(Hand(), { size - 10.0f, size - 10.0f });
		ui.EndBox();
		ui.SetTooltip(bare);
		ui.PopID();
		return false;
	}

	// All that is known of a thing. Returns another one, when it was clicked.
	const Item* About(UI::Context& ui, const Guide::Page& page, const Item& item)
	{
		constexpr std::size_t kLetters = 74, kClues = 6;
		const Item* next = nullptr;
		ui.BeginRow(10.0f);
		ui.Image(Picture(item), { 40.0f, 40.0f });
		ui.Text(item.Name(), 21.0f, Ink());
		if (!m_Before.empty() && Craft::Button(ui, "retour", "Back", true, 66.0f, Craft::Tone::Plain, 26.0f))
		{
			m_Subject = m_Before.back();
			m_Before.pop_back();
			m_Way = m_UsedPage = 0;
		}
		const auto* carried = dynamic_cast<const BlockItem*>(&item);
		if (carried && !page.Made.empty() && carried->Builds().Hardness() >= 0.0f)   // the others say it below
		{
			ui.Text("Break it with", 14.0f, Craft::Faded());
			const Item* tool = Session()->Help().ToolFor(carried->Builds());
			if (Maker(ui, 6300, tool, "By hand", 34.0f)) next = tool;
		}
		ui.EndRow();

		for (const std::string& note : page.Notes) Paragraph(ui, note, kLetters, Ink());

		if (!page.Made.empty())
		{
			m_Way %= int(page.Made.size());
			const Recipe& recipe = *page.Made[std::size_t(m_Way)];
			ui.BeginRow(10.0f);
			ui.Text("How to make it", 15.0f, Coral());
			if (page.Made.size() > 1 && Craft::Button(ui, "autre", std::format("Other way {}/{}", m_Way + 1, page.Made.size()), true, 118.0f, Craft::Tone::Plain, 24.0f)) ++m_Way;
			Reminders& kept = Session()->Kept();
			if (Craft::Button(ui, "rappel", kept.Holds(recipe) ? "Remove from view" : "Keep in view", true, 142.0f, Craft::Tone::Plain, 24.0f)) { kept.Toggle(recipe); m_NextNeeds = 0.0f; }
			ui.EndRow();
			UI::BoxStyle line;
			line.Dir = UI::Direction::Row;
			line.CrossAlign = UI::Align::Center;
			line.Gap = 5.0f;
			ui.BeginBox("recette", line);
			for (std::size_t i = 0; i < recipe.Pile.size(); ++i)
			{
				if (i > 0) ui.Text("+", 16.0f, Craft::Faded());
				if (Cell(ui, int(i) + 6100, *recipe.Pile[i].What, 40.0f, recipe.Pile[i].Count)) next = recipe.Pile[i].What;
			}
			ui.Text(">", 18.0f, Craft::Faded());
			const Item* station = Session()->Help().StationItem(recipe.Where);
			if (Maker(ui, 6150, station, "By hand, in the bag", 46.0f)) next = station;
			ui.Text(">", 18.0f, Craft::Faded());
			Cell(ui, 6151, item, 40.0f, recipe.Count);
			ui.EndBox();
		}

		if (!page.Found.empty())
		{
			// What it is broken out of comes in pictures, the rest in words, as much of it as there is room for.
			constexpr int kAcross = 4;
			std::vector<const Guide::Clue*> drawn, told;
			for (const Guide::Clue& clue : page.Found) (clue.Shown ? drawn : told).push_back(&clue);
			const std::size_t pictures = std::min(drawn.size(), std::size_t(kAcross * 2));
			const float room = 300.0f - 19.0f * float(page.Notes.size()) - (page.Made.empty() ? 0.0f : 78.0f) - (page.Used.empty() ? 0.0f : 72.0f) - 43.0f * float((pictures + kAcross - 1) / kAcross) - 26.0f - (pictures > 0 ? 40.0f : 0.0f);
			const std::size_t words = std::min(told.size(), std::size_t(std::max(1.0f, room / 20.0f)));
			ui.Text(page.Made.empty() ? "How to get it" : "Or", 15.0f, Coral());
			std::vector<std::pair<const Item*, std::string>> where;
			for (std::size_t i = 0; i < pictures; ++i)
			{
				const Guide::Clue& clue = *drawn[i];
				if (i % kAcross == 0) ui.BeginRow(8.0f);
				UI::BoxStyle pair;
				pair.Dir = UI::Direction::Row;
				pair.CrossAlign = UI::Align::Center;
				pair.Gap = 3.0f;
				ui.PushID(int(i) + 6400);
				ui.BeginBox("source", pair);
				if (Cell(ui, 0, *clue.Shown, 38.0f, 0)) next = clue.Shown;
				const std::string lies = clue.As == Guide::Clue::Way::Sought ? Guide::WhereIs(*clue.Shown) : std::string();
				ui.SetTooltip(lies.empty() ? clue.Text : clue.Text + "\n" + lies);
				if (!lies.empty() && where.size() < 2) where.emplace_back(clue.Shown, lies);
				if (clue.As == Guide::Clue::Way::Sought && clue.Share != "once ripe")   // a chest is opened, a crop picked
				{
					ui.Text("+", 14.0f, Craft::Faded());
					if (Maker(ui, 1, clue.With, "By hand", 38.0f)) next = clue.With;
				}
				if (!clue.Share.empty()) ui.Text(clue.Share, 13.0f, Craft::Faded());
				ui.EndBox();
				ui.PopID();
				if (i % kAcross == kAcross - 1 || i + 1 == pictures) ui.EndRow();
			}
			for (const auto& [block, lies] : where)   // the world, the layers and the countries
			{
				UI::BoxStyle line;
				line.Dir = UI::Direction::Row;
				line.CrossAlign = UI::Align::Center;
				line.Gap = 7.0f;
				ui.PushID(block->Key());
				ui.BeginBox("lieu", line);
				ui.Image(Picture(*block), { 20.0f, 20.0f });
				ui.BeginColumn(0.0f);
				for (std::size_t from = 0; from < lies.size();)
				{
					const std::size_t to = std::min(lies.find('\n', from), lies.size());
					Paragraph(ui, std::string_view(lies).substr(from, to - from), kLetters - 4, Craft::Leaf());
					from = to + 1;
				}
				ui.EndColumn();
				ui.EndBox();
				ui.PopID();
			}
			ui.BeginColumn(2.0f);
			for (std::size_t i = 0; i < words; ++i) Paragraph(ui, "- " + told[i]->Text, kLetters, Ink());
			ui.EndColumn();
			if (const std::size_t left = page.Found.size() - pictures - words; left > 0) ui.Text(left == 1 ? std::string("and another way") : std::format("and {} other ways", left), 13.0f, Craft::Faded());
		}

		if (!page.Used.empty())
		{
			constexpr int kShown = 11;
			const int pages = (int(page.Used.size()) + kShown - 1) / kShown;
			m_UsedPage %= pages;
			ui.BeginRow(10.0f);
			ui.Text("It goes into", 15.0f, Coral());
			if (pages > 1 && Craft::Button(ui, "suite", std::format("More {}/{}", m_UsedPage + 1, pages), true, 84.0f, Craft::Tone::Plain, 24.0f)) m_UsedPage = (m_UsedPage + 1) % pages;
			ui.EndRow();
			ui.BeginRow(4.0f);
			for (int i = m_UsedPage * kShown; i < std::min(int(page.Used.size()), (m_UsedPage + 1) * kShown); ++i)
				if (const Item* made = page.Used[std::size_t(i)]->Result; Cell(ui, i % kShown + 6200, *made, 38.0f, 0)) next = made;
			ui.EndRow();
		}
		return next;
	}

	// A text cut into lines of so many letters at most.
	static void Paragraph(UI::Context& ui, std::string_view text, std::size_t letters, UI::Color color)
	{
		while (!text.empty())
		{
			std::size_t cut = text.size();
			if (cut > letters) { cut = text.rfind(' ', letters); if (cut == std::string_view::npos) cut = letters; }
			ui.Text(text.substr(0, cut), 14.0f, color);
			text.remove_prefix(std::min(text.size(), cut + 1));
		}
	}

	void Loading(UI::Context& ui) const
	{
		const glm::vec2 view = Services()->Platform->ViewSize();
		Craft::Veil(ui, "voile", view.x, view.y, Dark(0.55f));
		Craft::BeginSheet(ui, "chargement", Services()->Options.World, 300.0f, true);
		const WorldStreamer& streamer = Session()->Streamer();
		ui.Text("Laying down the ground...", 17.0f, Ink());
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Gap = 3.0f;
		ui.BeginBox("avance", row);
		const float ready = streamer.Progress();
		for (int i = 0; i < 20; ++i)
		{
			ui.PushID(i);
			Craft::Fill(ui, "lit", Craft::Block(12.0f, 14.0f, float(i) < ready * 20.0f ? Coral() : Craft::Shade()));
			ui.PopID();
		}
		ui.EndBox();
		Craft::EndSheet(ui);
	}

	// Four dots around the sight when a blow lands; wider and red when it was the last one.
	void Hit(UI::Context& ui, const GameSession& session) const
	{
		const float age = session.SinceHit() / 0.22f;
		if (age >= 1.0f) return;
		const float far = 8.0f + (session.HitFell() ? 8.0f : 4.0f) * age;
		for (int i = 0; i < 4; ++i)
		{
			UI::BoxStyle dot = Pinned(0.5f, 0.5f);
			dot.Offset = { i % 2 ? far : -far, i / 2 ? far : -far };
			dot.Width = dot.Height = UI::Size::Fixed(session.HitFell() ? 5.0f : 3.5f);
			dot.Background = (session.HitFell() ? UI::Color::Hex(0xFF6A6A) : Chalk()).WithAlpha(1.0f - age);
			ui.PushID(i);
			ui.BeginBox("touche", dot);
			ui.EndBox();
			ui.PopID();
		}
	}

	// Four short marks around the center: they close in as the block gives way.
	void Sight(UI::Context& ui, float progress) const
	{
		const float gap = 7.0f * (1.0f - progress) + 2.0f;
		const UI::Color color = UI::Color::Lerp(Chalk(0.9f), Craft::Sand(), progress);
		const UI::Vec2 offsets[4] = { { -gap - 3.0f, 0 }, { gap + 3.0f, 0 }, { 0, -gap - 3.0f }, { 0, gap + 3.0f } };
		for (const bool shadow : { true, false })
			for (int i = 0; i < 4; ++i)
			{
				UI::BoxStyle mark = Pinned(0.5f, 0.5f);
				mark.Offset = { offsets[i].X + (shadow ? 1.0f : 0.0f), offsets[i].Y + (shadow ? 1.0f : 0.0f) };
				mark.Width = UI::Size::Fixed(i < 2 ? 6.0f : 2.0f);
				mark.Height = UI::Size::Fixed(i < 2 ? 2.0f : 6.0f);
				mark.Background = shadow ? Dark(0.6f) : color;
				ui.PushID(i + (shadow ? 4 : 0));
				Craft::Fill(ui, "vise", mark);
				ui.PopID();
			}
	}

	std::uint32_t Picture(const Item& item)
	{
		const auto [it, added] = m_Pictures.emplace(item.Id(), 0u);
		if (added)
		{
			constexpr int size = 96;   // six for a pixel of a drawing: they stay square at any scale
			it->second = Services()->Renderer->AddPicture(item.Picture(Session()->Tiles(), size), size);
		}
		return it->second;
	}

	// One of the drawings that is not of an item.
	std::uint32_t Drawing(const std::string& name, const glm::vec3& color)
	{
		const auto [it, added] = m_Drawings.emplace(name, 0u);
		if (added) it->second = Services()->Renderer->AddPicture(Sprites::Draw(name, color, 96), 96);
		return it->second;
	}
	// What someone wears in a place, or the shadow of what goes there.
	void Worn(UI::Context& ui, const Item* worn, const std::string& shadow, float size)
	{
		if (worn) { ui.Image(Picture(*worn), { size, size }); return; }
		const auto [it, added] = m_Drawings.emplace("shadow " + shadow, 0u);
		if (added) it->second = Services()->Renderer->AddPicture(Sprites::Shadow(shadow, 96), 96);
		ui.Image(it->second, { size, size });
	}
	std::uint32_t Hand() { return Drawing("hand", { 0.93f, 0.68f, 0.55f }); }

	// Whether what is in the hand breaks it and gets something out of it.
	static void Mark(UI::Context& ui, bool good)
	{
		static constexpr std::array<std::string_view, 7> kYes = { "......##", ".....##.", "....##..", "##.##...", ".####...", "..##....", "........" };
		static constexpr std::array<std::string_view, 7> kNo = { "##...##.", ".##.##..", "..###...", "..###...", ".##.##..", "##...##.", "........" };
		const Craft::Ink1 inks[] = { { '#', good ? UI::Color::Hex(0x3FA34D) : UI::Color::Hex(0xD0342C) } };
		Craft::Dots(ui, "marque", good ? kYes : kNo, 2.0f, inks);
	}

	// The name of the block one looks at, and the tool for it.
	void Looked(UI::Context& ui, GameSession& session)
	{
		const BlockHit& target = session.GetPlayer().Target();
		if (!Services()->Likes.NamesBlocks || !target.Hit) return;
		const Block& block = session.GetWorld().BlockAt(target.Block);
		const Item* shown = session.Items().Find(block.Key());
		std::string name = block.Name();
		bool ripe = false;
		if (const auto* crop = dynamic_cast<const CropBlock*>(&block))   // what grows, not what was sown
			if (const Item* yield = session.Items().Find(crop->Yield()))
			{
				const int grown = session.GetWorld().GetMeta(target.Block);
				shown = yield;
				ripe = grown >= CropBlock::kRipe;
				name = yield->Name() + (ripe ? ", ripe" : std::format(", {}% grown", grown * 100 / CropBlock::kRipe));
			}
		const Item* tool = session.Help().ToolFor(block);
		const ItemStack& held = session.GetPlayer().Bag().Held();
		const bool whole = block.Grade() == 0 || (!held.Empty() && held.What->Harvests(block)), quick = !tool || (!held.Empty() && held.What->BreakingSpeed(block) > 1.0f);

		const Creature* great = session.Creatures().Great();
		if (!great) great = session.Creatures().Elite(session.GetPlayer().GetBody().Position, 18.0f);
		UI::BoxStyle panel = Pinned(0.5f, 0.0f);
		panel.Offset = { 0.0f, great || session.Raid().On() ? 52.0f : 0.0f };
		panel.Dir = UI::Direction::Row;
		panel.CrossAlign = UI::Align::Center;
		panel.Gap = 9.0f;
		panel.Pad = UI::Padding::XY(10.0f, 4.0f);
		panel.Background = Craft::Paper(0.94f);
		panel.BorderWidth = 3.0f;
		panel.BorderColor = Craft::Wood();
		ui.BeginBox("regarde", panel);
		if (shown) ui.Image(Picture(*shown), { 32.0f, 32.0f });
		ui.BeginColumn(1.0f);
		ui.Text(name, 17.0f, Ink());
		if (ripe) ui.Text("Right click to pick it", 13.0f, Craft::Leaf());
		else if (block.Hardness() < 0.0f) ui.Text("Cannot be broken", 13.0f, Craft::Faded());
		else
		{
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.CrossAlign = UI::Align::Center;
			row.Gap = 5.0f;
			ui.BeginBox("outil", row);
			ui.Image(tool ? Picture(*tool) : Hand(), { 24.0f, 24.0f });
			Mark(ui, whole);
			const std::string with = !tool ? std::string("By hand") : block.Grade() > 0 ? tool->Name() + " or better" : tool->Name();
			ui.Text(with, 13.0f, !whole ? Coral() : quick ? Craft::Leaf() : Craft::Faded());   // grey: it does, slowly
			ui.EndBox();
		}
		ui.EndColumn();
		ui.EndBox();
		m_Under = 50.0f;
	}

	// A word of advice, when it is of use.
	void Advice(UI::Context& ui, GameSession& session)
	{
		const Tips& tips = session.Advice();
		const Tip* tip = tips.Current();
		if (!tip) return;
		UI::BoxStyle card = Pinned(1.0f, 0.0f);
		card.Offset = { 0.0f, Services()->Likes.ShowsMap ? kAround + 14.0f : 0.0f };
		card.Dir = UI::Direction::Row;
		card.CrossAlign = UI::Align::Center;
		card.Gap = 10.0f;
		card.Pad = UI::Padding::XY(10.0f, 7.0f);
		card.Background = Craft::Paper(0.96f);
		card.BorderWidth = 3.0f;
		card.BorderColor = Craft::Wood();
		ui.BeginBox("conseil", card);
		if (const Item* icon = session.Items().Find(tip->Icon)) ui.Image(Picture(*icon), { 32.0f, 32.0f });
		ui.BeginColumn(1.0f);
		ui.Text("Tip", 13.0f, Coral());
		Paragraph(ui, tip->Text, 32, Ink());
		ui.EndColumn();
		ui.EndBox();
	}

	void Contents(UI::Context& ui, const ItemStack& stack, float size = 32.0f)
	{
		if (stack.Empty()) return;
		ui.Image(Picture(*stack.What), { size, size });
		if (stack.Set)
		{
			const glm::vec3& color = stack.Set->Color();
			UI::BoxStyle set = Pinned(1.0f, 0.0f);
			set.Width = set.Height = UI::Size::Fixed(11.0f);
			set.BorderWidth = 2.0f;
			set.BorderColor = Dark();
			set.Background = UI::Color(color.r, color.g, color.b, 1.0f);
			ui.BeginBox("rune", set);
			ui.EndBox();
		}
		if (stack.What->Lifetime() > 0) { Wear(ui, stack); return; }
		if (const auto dot = stack.What->Dot(stack.Wear))
		{
			UI::BoxStyle paint = Pinned(1.0f, 1.0f);
			paint.Width = paint.Height = UI::Size::Fixed(14.0f);
			paint.BorderWidth = 2.0f;
			paint.BorderColor = Dark();
			paint.Background = UI::Color(dot->r, dot->g, dot->b, 1.0f);
			ui.BeginBox("teinte", paint);
			ui.EndBox();
			return;
		}
		if (stack.Count < 2) return;
		UI::BoxStyle badge = Pinned(1.0f, 1.0f);
		badge.Offset = { -3.0f, -1.0f };
		ui.BeginBox("compte", badge);
		Say(ui, std::format("{}", stack.Count), 15.0f, Chalk());
		ui.EndBox();
	}

	// What is left of a tool: a line that shortens and reddens.
	void Wear(UI::Context& ui, const ItemStack& stack) const
	{
		if (stack.Wear == 0) return;
		const float left = 1.0f - float(stack.Wear) / float(stack.Lifetime());
		UI::BoxStyle groove = Pinned(0.5f, 1.0f);
		groove.Offset = { 0.0f, -4.0f };
		groove.Pad = UI::Padding::All(1.0f);
		groove.Width = UI::Size::Fixed(34.0f);
		groove.Height = UI::Size::Fixed(5.0f);
		groove.Background = Dark();
		ui.BeginBox("usure", groove);
		Craft::Fill(ui, "reste", Craft::Block(2.0f + 30.0f * left, 3.0f, UI::Color::Lerp(UI::Color::Hex(0xE9562F), UI::Color::Hex(0x8BD06A), left)));
		ui.EndBox();
	}

	// At the bottom: what is at hand, health on its left, warmth (and breath) on its right.
	void Belt(UI::Context& ui, GameSession& session)
	{
		const Inventory& bag = session.GetPlayer().Bag();
		const bool alive = !session.GetPlayer().Flying;
		UI::BoxStyle foot = Pinned(0.5f, 1.0f);
		foot.CrossAlign = UI::Align::Center;
		foot.Offset = { 0.0f, 4.0f };
		foot.Gap = 6.0f;
		ui.BeginBox("pied", foot);
		if (m_NameTime > 0.0f && !bag.Held().Empty()) Say(ui, Facts::TitleOf(bag.Held()), 18.0f, Chalk(std::min(1.0f, m_NameTime * 2.0f)));

		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.CrossAlign = UI::Align::End;
		row.Gap = 12.0f;
		ui.BeginBox("rang", row);
		UI::BoxStyle side;   // both as wide: the belt stays in the middle
		side.Dir = UI::Direction::Row;
		side.Width = UI::Size::Fixed(92.0f);
		side.Gap = 10.0f;
		side.CrossAlign = UI::Align::End;
		side.MainJustify = UI::Justify::End;
		const Vitals& vitals = session.GetPlayer().Health();
		ui.BeginBox("gauche", side);
		if (alive) Pile(ui, "vigueur", vitals.Vigour(), UI::Color::Hex(0x9E2F45), UI::Color::Hex(0xF0687A), kHeart);
		ui.EndBox();

		UI::BoxStyle tray;
		tray.Dir = UI::Direction::Row;
		tray.Pad = UI::Padding::All(5.0f);
		tray.Gap = 3.0f;
		tray.Background = Craft::Wood();
		tray.BorderWidth = 2.0f;
		tray.BorderColor = Dark();
		ui.BeginBox("ceinture", tray);
		for (int i = 0; i < Inventory::kBelt; ++i)
		{
			ui.PushID(i);
			UI::BoxStyle place = Craft::Hollow(kSlot, i == bag.Selected());
			if (i != bag.Selected()) { place.Background = UI::Color::Hex(0x4A3128); place.BorderColor = UI::Color::Hex(0x3A251F); }
			ui.BeginBox("place", place);
			UI::BoxStyle number = Pinned(0.0f, 0.0f);
			number.Offset = { 4.0f, 1.0f };
			ui.BeginBox("numero", number);
			ui.Text(std::format("{}", i + 1), 11.0f, i == bag.Selected() ? Craft::Faded() : Chalk(0.45f));
			ui.EndBox();
			Contents(ui, bag.At(i));
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();

		side.MainJustify = UI::Justify::Start;
		ui.BeginBox("droite", side);
		if (alive) Pile(ui, "chaleur", vitals.Warmth(), UI::Color::Hex(0xC9502E), UI::Color::Hex(0xFFC65E), kFlame);
		if (alive && vitals.Breath() < 99.0f) Pile(ui, "souffle", vitals.Breath(), UI::Color::Hex(0x2B7A9C), UI::Color::Hex(0xA8E8F2), kBubble);
		ui.EndBox();
		ui.EndBox();
		ui.EndBox();
	}

	// Click a stack, then where it goes; with chests open, a click puts it there.
	void Bag(UI::Context& ui, GameSession& session, const std::function<void(int)>& send)
	{
		Inventory& bag = session.GetPlayer().Bag();
		Craft::BeginSheet(ui, "sac", "Bag");
		Person(ui, session);
		const int rows = bag.Slots() / Inventory::kBelt;
		const float place = rows > 5 ? 34.0f : rows > 4 ? 38.0f : kSlot;   // the sheet keeps its height
		if (m_Carried >= bag.Slots()) m_Carried = -1;
		for (int row = 0; row < rows; ++row)
		{
			if (row == rows - 1) ui.Text("On the belt", 14.0f, Craft::Faded());
			ui.BeginRow(4.0f);
			for (int i = 0; i < Inventory::kBelt; ++i)
			{
				const int slot = (row + 1) % rows * Inventory::kBelt + i;   // the belt last
				ui.PushID(slot + 100);
				const bool clicked = Craft::BeginSlot(ui, "place", place, slot == m_Carried);
				Contents(ui, bag.At(slot), place < 38.0f ? 26.0f : place < kSlot ? 29.0f : 32.0f);
				ui.EndBox();
				if (ui.IsLastItemRightClicked()) { Tell(session, Wardrobe::PutOn(session.GetPlayer(), slot)); m_Carried = -1; }
				if (!bag.At(slot).Empty()) { Label(ui, Facts::Sheet(bag.At(slot))); Point(ui, *bag.At(slot).What); }
				ui.PopID();
				if (!clicked) continue;
				if (send) { send(slot); continue; }
				if (m_Carried < 0) { if (!bag.At(slot).Empty()) m_Carried = slot; }
				else { bag.Swap(m_Carried, slot); m_Carried = -1; }
			}
			ui.EndRow();
		}
		ui.BeginRow(8.0f);
		if (Craft::Button(ui, "trier", "Tidy", true, 90.0f)) { bag.Tidy(Inventory::kBelt); m_Carried = -1; }
		ui.SetTooltip("Sorts the bag. The belt stays as it is");
		if (Craft::Button(ui, "renvoyer", "To the chests", !session.ChestsBy(session.GetPlayer().GetBody().Position).empty(), 140.0f)) { session.PutAway(); m_Carried = -1; }
		ui.SetTooltip("Sends to the chests near by what they hold some of already. The belt stays as it is");
		Bin(ui, session);
		ui.EndRow();
		ui.Text(send ? "Click a stack to put it away." : m_Carried >= 0 ? "Now click where it goes." : "Click: move a stack. Right click: wear it. Shift: what it is good for. G: more.", 13.0f, Craft::Faded());
		Craft::EndSheet(ui);
	}

	// A click with something in hand throws it away, a click without takes the last thing back.
	void Bin(UI::Context& ui, GameSession& session)
	{
		Trash& trash = session.Rubbish();
		Inventory& bag = session.GetPlayer().Bag();
		const ItemStack& last = trash.Last();
		const bool clicked = ui.BeginButtonBox("corbeille", Craft::Hollow(34.0f, m_Carried >= 0)).Clicked;
		if (last.Empty()) Worn(ui, nullptr, "trash", 24.0f);
		else Contents(ui, last, 26.0f);
		ui.EndBox();
		ui.SetTooltip(m_Carried >= 0 ? "Trash: click to throw it away" : last.Empty() ? "Trash: click a stack, then here" : "Trash: click to take back the " + last.What->Name());
		if (!clicked) return;
		if (m_Carried >= 0) { trash.Throw(bag, m_Carried); m_Carried = -1; }
		else if (!last.Empty() && !trash.TakeBack(bag)) session.Tell("The bag is full");
	}

	// What is kept on a shelf. A click sends a stack to the other side.
	void Shelf(UI::Context& ui, GameSession& session, Inventory& kept, const char* name)
	{
		constexpr int kAcross = 4;
		constexpr float kSmall = 42.0f;
		Craft::BeginSheet(ui, "rangement", name);
		for (int row = 0; row < Inventory::kSlots / kAcross; ++row)
		{
			ui.BeginRow(4.0f);
			for (int slot = row * kAcross; slot < (row + 1) * kAcross; ++slot)
			{
				ui.PushID(slot + 1200);
				const bool clicked = Craft::BeginSlot(ui, "place", kSmall);
				Contents(ui, kept.At(slot));
				ui.EndBox();
				if (!kept.At(slot).Empty()) { Label(ui, Facts::Sheet(kept.At(slot))); Point(ui, *kept.At(slot).What); }
				ui.PopID();
				if (clicked) kept.Hand(slot, session.GetPlayer().Bag());
			}
			ui.EndRow();
		}
		if (Craft::Button(ui, "trier_coffre", "Tidy", true, 90.0f)) kept.Tidy();
		Craft::EndSheet(ui);
	}

	// The land around, in the corner, north at the top. The renderer draws it; here are its frame and the marks.
	void Around(UI::Context& ui, GameSession& session)
	{
		if (!Services()->Likes.ShowsMap) return;
		constexpr float kEdge = 4.0f, kInside = kAround - 2.0f * kEdge;
		UI::BoxStyle frame = Pinned(1.0f, 0.0f);
		frame.Width = frame.Height = UI::Size::Fixed(kAround);
		frame.BorderWidth = kEdge;
		frame.BorderColor = Craft::Wood();
		ui.BeginBox("alentours", frame);
		const glm::vec3 at = session.GetPlayer().GetBody().Position;
		if (UI::Rect rect; ui.GetBoxRect("alentours", rect))
		{
			const glm::vec2 view = Services()->Platform->ViewSize();
			session.Around().Draw(at, session.GetPlayer().Yaw, m_Around);
			m_Around.Where = glm::vec4((rect.X + kEdge * 0.5f) / view.x, (rect.Y + kEdge * 0.5f) / view.y, (rect.X + kAround - kEdge * 0.5f) / view.x, (rect.Y + kAround - kEdge * 0.5f) / view.y);
			Services()->Renderer->SetMap(m_Around);
		}
		UI::BoxStyle north = Pinned(0.5f, 0.0f);
		north.Offset = { 0.0f, 3.0f };
		ui.BeginBox("nord", north);
		Say(ui, "N", 13.0f, Chalk());
		ui.EndBox();
		int index = 0;
		const auto mark = [&](const glm::vec2& where, std::uint32_t color, bool always)
		{
			const glm::vec2 away = (where - glm::vec2(at.x, at.z)) / float(MapPicture::kShown);
			const float most = std::max(std::abs(away.x), std::abs(away.y));
			const bool out = most > 0.46f;
			if (out && !always) return;                    // those one follows stay on the edge
			const glm::vec2 on = (out ? away * (0.46f / most) : away) + 0.5f;
			const float size = out ? 7.0f : 9.0f;
			UI::BoxStyle dot = Craft::Block(size, size, UI::Color::Hex(color));
			dot.Floating = true;
			dot.Offset = { kEdge + on.x * kInside - size * 0.5f, kEdge + on.y * kInside - size * 0.5f };
			dot.BorderWidth = 2.0f;
			dot.BorderColor = Dark();
			ui.PushID(3800 + index++);
			Craft::Fill(ui, "point", dot);
			ui.PopID();
		};
		for (const auto& [where, name] : session.Ways()) mark({ float(where[0]) + 0.5f, float(where[2]) + 0.5f }, 0x8FF0E0, false);
		if (session.CampIsHere()) mark({ session.Camp().x, session.Camp().z }, 0xE9562F, true);
		for (const Pins::Pin& pin : session.Marks().All()) mark(glm::vec2(pin.At) + 0.5f, Pins::kColors[pin.Color], true);
		for (const LostBags::Bag& bag : session.Lost().All()) mark({ bag.At.x, bag.At.z }, kLostColor, true);
		ui.EndBox();
	}

	// The land already seen: runs of squares of the same colour. The wheel goes further away, the left
	// button drags it, a click puts a mark or takes it away, the right button comes back to the player.
	void Map(UI::Context& ui, GameSession& session, int zoom)
	{
		constexpr int kWide = 50, kHigh = 28;
		constexpr float kSquare = 11.0f;
		const int step = 1 << zoom;                              // squares of the atlas in one of the map
		const float scale = kSquare / float(Atlas::kSquare * step);   // units for a block
		const glm::vec3 at = session.GetPlayer().GetBody().Position;
		if (Services()->Platform->ButtonHeld(1)) m_MapAway = { 0.0f, 0.0f };
		const auto corner = [&](float middle, int squares) { return int(std::floor(middle / float(Atlas::kSquare * step))) - squares / 2; };
		const int left = corner(at.x + m_MapAway.x, kWide), top = corner(at.z + m_MapAway.y, kHigh);
		Craft::BeginSheet(ui, "carte", "Map", 0.0f, true);
		UI::BoxStyle land;
		land.Width = UI::Size::Fixed(kSquare * float(kWide));
		land.Height = UI::Size::Fixed(kSquare * float(kHigh));
		land.Background = Craft::Shade();
		const UI::Interaction mouse = ui.BeginButtonBox("terres", land);
		const UI::Vec2 cursor = ui.GetMousePosition();
		if (mouse.Pressed) { m_Dragged = 0.0f; m_DragFrom = { cursor.X, cursor.Y }; }
		if (mouse.Held)
		{
			const glm::vec2 moved = glm::vec2(cursor.X, cursor.Y) - m_DragFrom;
			m_DragFrom = { cursor.X, cursor.Y };
			m_Dragged += glm::length(moved);
			if (m_Dragged > 5.0f) m_MapAway = glm::clamp(m_MapAway - moved / scale, glm::vec2(-6000.0f), glm::vec2(6000.0f));
		}
		if (UI::Rect rect; mouse.Clicked && m_Dragged <= 5.0f && ui.GetBoxRect("terres", rect))
			session.Mark({ int(std::floor((cursor.X - rect.X) / scale)) + left * Atlas::kSquare * step, int(std::floor((cursor.Y - rect.Y) / scale)) + top * Atlas::kSquare * step }, 9.0f / scale);
		const auto seen = [&](int x, int z) { return session.Map().Find((left + x) * step + step / 2, (top + z) * step + step / 2); };
		for (int z = 0; z < kHigh; ++z)
		{
			ui.PushID(z + 2000);
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.Height = UI::Size::Fixed(kSquare);
			ui.BeginBox("rang", row);
			for (int x = 0; x < kWide;)
			{
				const glm::vec3* color = seen(x, z);
				const int from = x;
				for (++x; x < kWide; ++x)
				{
					const glm::vec3* next = seen(x, z);
					if ((next == nullptr) != (color == nullptr) || (next && *next != *color)) break;
				}
				UI::BoxStyle run;
				run.Width = UI::Size::Fixed(kSquare * float(x - from));
				run.Height = UI::Size::Fixed(kSquare);
				if (color) run.Background = UI::Color{ color->r, color->g, color->b, 1.0f };
				ui.PushID(from);
				ui.BeginBox("terre", run);
				ui.EndBox();
				ui.PopID();
			}
			ui.EndBox();
			ui.PopID();
		}
		const auto mark = [&](const char* id, glm::vec3 where, float size, UI::Color color)
		{
			const float x = where.x * scale - float(left) * kSquare, y = where.z * scale - float(top) * kSquare;
			if (x < 0.0f || y < 0.0f || x > kSquare * float(kWide) || y > kSquare * float(kHigh)) return;
			UI::BoxStyle dot = Pinned(0.0f, 0.0f);
			dot.Offset = { x - size * 0.5f, y - size * 0.5f };
			dot.Width = dot.Height = UI::Size::Fixed(size);
			dot.Background = color;
			dot.BorderWidth = 2.0f;
			dot.BorderColor = Dark();
			ui.BeginBox(id, dot);
			ui.EndBox();
		};
		// The hamlets and the great ruins, wherever their land was seen. Each square is asked once, one a frame.
		const auto known = [&](const glm::ivec3& there) { return session.Map().Find(Atlas::SquareOf(float(there.x)), Atlas::SquareOf(float(there.z))) != nullptr; };
		bool asked = false;
		const auto all = [&](const char* id, auto& kept, int spacing, const auto& ask, UI::Color color)
		{
			const auto square = [&](int v) { return int(std::floor(float(v * Atlas::kSquare * step) / float(spacing))); };
			for (int z = square(top); z <= square(top + kHigh); ++z)
				for (int x = square(left); x <= square(left + kWide); ++x)
				{
					auto found = kept.find({ session.WhichRealm(), x, z });
					if (found == kept.end())
					{
						if (asked) continue;
						asked = true;
						found = kept.emplace(std::array{ session.WhichRealm(), x, z }, ask(glm::ivec2(x, z))).first;
					}
					if (!found->second || !known(*found->second)) continue;
					ui.PushID(x * 131 + z + 40000);
					mark(id, glm::vec3(*found->second), 10.0f - float(zoom), color);
					ui.PopID();
				}
		};
		all("hameau", m_Hamlets, Hamlet::kSpacing, [&](const glm::ivec2& square) { return session.HamletIn(square); }, UI::Color::Hex(0xFFD27A));
		all("ruine", m_Ruins, Landmark::kSpacing, [&](const glm::ivec2& square) { const auto site = session.SiteIn(square); return site ? std::optional(site->Foot) : std::nullopt; }, UI::Color::Hex(0xB59AE0));
		if (session.WhichRealm() == 0)
			for (std::size_t i = 0; i < session.Asked().All().size(); ++i)   // where the errands lead
			{
				const Errands::Taken& taken = session.Asked().All()[i];
				const bool going = taken.What.What == Errand::Kind::Carry && taken.Done == 0;
				ui.PushID(int(i) + 3000);
				if (const auto there = session.HamletIn(going ? taken.What.To : taken.From.Square())) mark("service", glm::vec3(*there), 7.0f, UI::Color::Hex(0x7FE0B0));
				ui.PopID();
			}
		int stone = 0;
		for (const auto& [where, name] : session.Ways())
		{
			ui.PushID(3400 + stone++);
			mark("borne", glm::vec3(where[0], where[1], where[2]), 9.0f, UI::Color::Hex(0x8FF0E0));
			ui.PopID();
		}
		for (std::size_t i = 0; i < session.Lost().All().size(); ++i)
		{
			ui.PushID(int(i) + 3500);
			mark("perdu", session.Lost().All()[i].At, 13.0f, UI::Color::Hex(kLostColor));
			ui.PopID();
		}
		if (session.CampIsHere()) mark("camp", session.Camp(), 10.0f, UI::Color::Hex(0xE9562F));
		for (std::size_t i = 0; i < session.Marks().All().size(); ++i)
		{
			const Pins::Pin& pin = session.Marks().All()[i];
			ui.PushID(int(i) + 3600);
			mark("repere", glm::vec3(float(pin.At.x), 0.0f, float(pin.At.y)), 13.0f, UI::Color::Hex(Pins::kColors[pin.Color]));
			ui.PopID();
		}
		const float yaw = session.GetPlayer().Yaw;
		mark("devant", at + glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw)) * 13.0f * float(step), 7.0f, Chalk());
		mark("moi", at, 12.0f, Chalk());
		ui.EndBox();
		UI::BoxStyle key;   // what each colour is
		key.Dir = UI::Direction::Row;
		key.CrossAlign = UI::Align::Center;
		key.Gap = 6.0f;
		ui.BeginBox("legende", key);
		struct Meaning { const char* Name; std::uint32_t Color; };
		int index = 0;
		for (const Meaning& one : { Meaning{ "You", 0xFFF6E2 }, { "Camp", 0xE9562F }, { "Hamlet", 0xFFD27A }, { "Errand", 0x7FE0B0 }, { "Great ruin", 0xB59AE0 }, { "Travel Stone", 0x8FF0E0 }, { "Lost bag", kLostColor } })
		{
			UI::BoxStyle dot = Craft::Block(11.0f, 11.0f, UI::Color::Hex(one.Color));
			dot.BorderWidth = 2.0f;
			dot.BorderColor = Dark();
			ui.PushID(index++);
			Craft::Fill(ui, "point", dot);
			ui.Text(std::string(one.Name) + "   ", 14.0f, Ink());
			ui.PopID();
		}
		ui.EndBox();
		ui.Text("Wheel: closer or further.   Drag to move, right button to come back.   Click: put a mark, or take it away.", 14.0f, Craft::Faded());
		Craft::EndSheet(ui);
	}

	// Where the marks of the map are, on the view, and how far.
	void Marks(UI::Context& ui, GameSession& session) const
	{
		constexpr float kNear = 12.0f, kEdge = 26.0f;
		const Player& player = session.GetPlayer();
		const glm::vec2 view = Services()->Platform->ViewSize();
		const float tall = std::tan(glm::radians(Services()->Likes.FieldOfView) * 0.5f), wide = tall * view.x / view.y;
		const glm::vec3 eye = player.Eye(), ahead = player.Forward();
		const glm::vec3 right(std::cos(player.Yaw), 0.0f, -std::sin(player.Yaw)), up = glm::cross(right, ahead);
		int index = 0;
		struct Sign { glm::vec2 At; std::uint32_t Color; float Near; };
		std::vector<Sign> signs;
		for (const Pins::Pin& pin : session.Marks().All()) signs.push_back({ glm::vec2(pin.At) + 0.5f, Pins::kColors[pin.Color], kNear });
		for (const LostBags::Bag& bag : session.Lost().All()) signs.push_back({ { bag.At.x, bag.At.z }, kLostColor, 4.0f });
		for (const Sign& one : signs)
		{
			const int id = index++;
			const glm::vec2 gap = one.At - glm::vec2(eye.x, eye.z);
			const float far = glm::length(gap);
			if (far < one.Near) continue;
			const glm::vec3 way(gap.x / far, 0.0f, gap.y / far);   // at the height of the eyes
			const float deep = glm::dot(way, ahead);
			if (deep < 0.1f) continue;   // behind
			const float x = (0.5f + 0.5f * glm::dot(way, right) / (deep * wide)) * view.x, y = (0.5f - 0.5f * glm::dot(way, up) / (deep * tall)) * view.y;
			if (x < kEdge || x > view.x - kEdge) continue;
			UI::BoxStyle sign = Pinned(0.0f, 0.0f);
			sign.Offset = { x - 30.0f, glm::clamp(y, 70.0f, view.y - 120.0f) - 24.0f };
			sign.Width = UI::Size::Fixed(60.0f);
			sign.CrossAlign = UI::Align::Center;
			sign.Gap = 2.0f;
			ui.PushID(id + 3700);
			ui.BeginBox("repere", sign);
			UI::BoxStyle dot = Craft::Block(11.0f, 11.0f, UI::Color::Hex(one.Color));
			dot.BorderWidth = 2.0f;
			dot.BorderColor = Dark();
			Craft::Fill(ui, "point", dot);
			Craft::Say(ui, std::to_string(int(far)), 16.0f, Chalk());
			ui.EndBox();
			ui.PopID();
		}
	}

	// The journal: a chapter at a time (1 to 5, or the wheel), and how to do each thing.
	void Goals(UI::Context& ui, GameSession& session, int shown) const
	{
		const Journal& journal = session.Goals();
		const auto& all = Journal::All();
		const glm::vec2 view = Services()->Platform->ViewSize();
		Craft::Veil(ui, "voile", view.x, view.y, Dark(0.35f));
		Craft::BeginSheet(ui, "journal", "Journal", 0.0f, true);
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Gap = 20.0f;
		ui.BeginBox("chapitres", row);
		for (int chapter = 0; chapter < Journal::kChapters; ++chapter)
		{
			int done = 0, count = 0;
			for (std::size_t i = 0; i < all.size(); ++i) if (all[i].Chapter == chapter) { ++count; done += journal.IsDone(i); }
			ui.Text(std::format("{}  {}  {}/{}", chapter + 1, Journal::ChapterName(chapter), done, count), 16.0f, chapter == shown ? Coral() : Craft::Faded());
		}
		ui.EndBox();

		std::vector<std::size_t> goals;
		for (std::size_t i = 0; i < all.size(); ++i) if (all[i].Chapter == shown) goals.push_back(i);
		const std::size_t half = (goals.size() + 1) / 2;
		row.CrossAlign = UI::Align::Start;
		ui.BeginBox("buts", row);
		for (std::size_t side = 0; side < 2; ++side)
		{
			UI::BoxStyle column;
			column.Width = UI::Size::Fixed(386.0f);
			column.Gap = 1.0f;
			ui.PushID(int(side));
			ui.BeginBox("colonne", column);
			for (std::size_t at = side * half; at < std::min(goals.size(), (side + 1) * half); ++at) Aim(ui, journal, goals[at]);
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
		ui.Text("In any order. Each one gives you something. 1 to 5 or the wheel to turn the pages, J to close. G: the Guide, how to get and use each thing.", 13.0f, Craft::Faded());
		Craft::EndSheet(ui);
	}

	// A goal of the journal, and how to go about it while it is not done.
	static void Aim(UI::Context& ui, const Journal& journal, std::size_t which)
	{
		const Goal& goal = Journal::All()[which];
		const bool done = journal.IsDone(which);
		const UI::Color color = done ? Craft::Leaf() : Ink();
		UI::BoxStyle line;
		line.Dir = UI::Direction::Row;
		line.CrossAlign = UI::Align::Center;
		line.Gap = 7.0f;
		ui.PushID(int(which) + 10);
		ui.BeginBox("but", line);
		UI::BoxStyle dot;
		dot.Width = dot.Height = UI::Size::Fixed(11.0f);
		dot.Background = done ? color : Craft::Shade();
		dot.BorderWidth = 2.0f;
		dot.BorderColor = done ? color : Craft::Crease();
		ui.BeginBox("point", dot);
		ui.EndBox();
		ui.Text(goal.Count > 1 && !done ? std::format("{} ({}/{})", goal.Title, journal.Progress(which), goal.Count) : std::string(goal.Title), 14.0f, color);
		ui.EndBox();
		if (!done) ui.Text(std::string("     ") + goal.Hint, 13.0f, Craft::Faded());
		ui.PopID();
	}

	// The talents: a column for each calling, two by two. A click takes one.
	void Gifts(UI::Context& ui, GameSession& session)
	{
		const auto& all = Talents::All();
		const Talents& gifts = session.Gifts();
		const glm::vec2 view = Services()->Platform->ViewSize();
		Craft::Veil(ui, "voile", view.x, view.y, Dark(0.35f));
		Craft::BeginSheet(ui, "talents", "Talents", 0.0f, true);
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Gap = 16.0f;
		ui.BeginBox("voies", row);
		for (int i = 0; i < kCallings; ++i)
		{
			const Calling calling = static_cast<Calling>(i);
			UI::BoxStyle column;
			column.Width = UI::Size::Fixed(252.0f);
			column.Gap = 5.0f;
			ui.PushID(i + 5000);
			ui.BeginBox("voie", column);
			ui.Text(std::format("{} {}", Callings::Name(calling), session.Learnt().Rank(calling)), 18.0f, Coral());
			for (std::size_t talent = 0; talent < all.size(); ++talent)
			{
				if (all[talent].Of != calling) continue;
				const bool reached = Talents::Reached(talent, session.Learnt()), has = gifts.Has(talent), can = session.CanTake(talent);
				if (talent % 2 == 0) ui.Text(std::format("Rank {}", all[talent].Rank), 13.0f, reached ? Ink() : Craft::Faded());
				UI::BoxStyle card;
				card.Width = UI::Size::Fixed(252.0f);
				card.Pad = UI::Padding::XY(12.0f, 6.0f);
				card.Gap = 1.0f;
				ui.PushID(int(talent));
				const bool over = can && ui.PeekInteraction("talent").Hovered;
				card.Background = has ? UI::Color::Hex(0xBFD4A2) : over ? UI::Color::Hex(0xF8F0DC) : can ? Craft::Paper() : Craft::Shade();
				card.BorderWidth = 2.0f;
				card.BorderColor = has ? Craft::Leaf() : can && !gifts.Swaps(talent) ? Coral() : Craft::Crease();
				const bool clicked = ui.BeginButtonBox("talent", card).Clicked;
				ui.Text(all[talent].Name, 15.0f, reached ? Ink() : Craft::Faded());
				ui.Text(all[talent].Told, 13.0f, Craft::Faded());
				ui.EndBox();
				ui.PopID();
				if (clicked) session.Take(talent);
			}
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
		ui.Text("One of each two. Taking the other one later costs an Upgrade Salt. K to close.", 13.0f, Craft::Faded());
		Craft::EndSheet(ui);
	}

	// What the sign one looks at says.
	void Read(UI::Context& ui, const std::string& note) const
	{
		if (note.empty()) return;
		UI::BoxStyle board = Pinned(0.5f, 0.5f);
		board.Offset = { 0.0f, 62.0f };
		board.Pad = UI::Padding::XY(18.0f, 9.0f);
		board.Background = Craft::Paper();
		board.BorderWidth = 3.0f;
		board.BorderColor = Craft::Wood();
		ui.BeginBox("panneau", board);
		ui.Text(note, 17.0f, Ink());
		ui.EndBox();
	}

	void Note(UI::Context& ui, GameSession& session, PlayerScript& player)
	{
		const bool opened = !std::exchange(m_Writing, true);
		if (opened) m_Note = session.NoteAt(player.OpenedAt());
		OpenPanel(ui, "Sign");
		UI::InputTextOptions options;
		options.Placeholder = "Write something...";
		options.Width = UI::Size::Fixed(230.0f);
		options.MaxLength = 60;
		if (opened) ui.SetKeyboardFocus("##panneau");   // one can write at once
		if (ui.InputText("##panneau", m_Note, options)) session.Write(player.OpenedAt(), m_Note);
		const bool done = ui.IsLastItemSubmitted();
		if (Button(ui, "ecrire", "Done", true) || done) player.CloseBag();
		Craft::EndSheet(ui);
	}

	// A Travel Stone: its name, and the others one can go to, the nearest first.
	void Ways(UI::Context& ui, GameSession& session, PlayerScript& player)
	{
		constexpr int kPerPage = 7;
		const glm::ivec3 here = player.OpenedAt();
		const std::array<int, 3> mine{ here.x, here.y, here.z };
		const auto& ways = session.Ways();
		if (!m_Writing)
		{
			m_Writing = true;
			m_WayPage = 0;
			const auto known = ways.find(mine);
			m_Note = known == ways.end() ? std::string() : known->second;
		}
		OpenPanel(ui, "Travel Stone");
		UI::InputTextOptions options;
		options.Placeholder = "Its name";
		options.Width = UI::Size::Fixed(230.0f);
		options.MaxLength = 22;
		if (ui.InputText("##borne", m_Note, options) && !m_Note.empty()) session.NameWay(here, m_Note);
		struct Way { glm::ivec3 At; std::string Name; float Far; };
		std::vector<Way> others;
		for (const auto& [at, name] : ways)
			if (at != mine) others.push_back({ { at[0], at[1], at[2] }, name, glm::length(glm::vec2(at[0] - here.x, at[2] - here.z)) });
		std::sort(others.begin(), others.end(), [](const Way& a, const Way& b) { return a.Far < b.Far; });
		if (others.empty()) ui.Text("Find another one, or make it.", 13.0f, Craft::Faded());
		else ui.Text("Go to, for a little warmth:", 13.0f, Craft::Faded());
		const int pages = std::max(1, (int(others.size()) + kPerPage - 1) / kPerPage);
		m_WayPage %= pages;
		std::optional<glm::ivec3> to;
		for (int i = m_WayPage * kPerPage; i < std::min(int(others.size()), (m_WayPage + 1) * kPerPage); ++i)
		{
			ui.PushID(i + 5000);
			const Way& way = others[std::size_t(i)];
			if (Button(ui, "aller", std::format("{}   {:.0f} blocks", way.Name, way.Far).c_str(), true)) to = way.At;
			ui.PopID();
		}
		if (pages > 1 && Button(ui, "suite", std::format("More  {} / {}", m_WayPage + 1, pages).c_str(), true)) ++m_WayPage;
		Craft::EndSheet(ui);
		if (to && session.TakeWay(*to)) player.CloseBag();
	}

	// Every chest of a storage network at once: what they hold, or what can be made of it.
	void Network(UI::Context& ui, GameSession& session, StorageNetwork& network)
	{
		if (!network.HasCore())
		{
			OpenPanel(ui, "Storage Terminal");
			ui.Text("Nothing answers.", 14.0f, Ink());
			ui.Text("Link a Storage Core with cables.", 13.0f, Craft::Faded());
			Craft::EndSheet(ui);
			return;
		}
		if (m_Making) { Workshop(ui, session, Station::Network, &network); return; }

		constexpr int kAcross = 7, kPerPage = kAcross * 5;
		constexpr float kSmall = 42.0f, kWide = kSmall * kAcross + 4.0f * (kAcross - 1);
		if (m_NextList <= 0.0f) { m_Kept = network.List(m_Search); m_NextList = 0.25f; }
		Craft::BeginSheet(ui, "reseau", "Storage Terminal", kWide);
		Tabs(ui);
		ui.Text(std::format("{} chests, {} of {} slots used", network.Chests(), network.Used(), network.Slots()), 13.0f, Craft::Faded());
		Search(ui, kWide);
		const int pages = std::max(1, (int(m_Kept.size()) + kPerPage - 1) / kPerPage);
		m_KeptPage = std::min(m_KeptPage, pages - 1);
		Inventory& bag = session.GetPlayer().Bag();
		for (int row = 0; row < kPerPage / kAcross; ++row)
		{
			ui.BeginRow(4.0f);
			for (int i = 0; i < kAcross; ++i)
			{
				const std::size_t index = std::size_t(m_KeptPage * kPerPage + row * kAcross + i);
				ui.PushID(row * kAcross + i + 1500);
				const bool clicked = Craft::BeginSlot(ui, "place", kSmall);
				const bool one = ui.IsLastItemRightClicked();
				const ItemStack stack = index < m_Kept.size() ? m_Kept[index].What : ItemStack{};
				Contents(ui, stack);
				ui.EndBox();
				if (!stack.Empty()) { Label(ui, Facts::Sheet(stack).insert(Facts::TitleOf(stack).size(), std::format(" x{}", stack.Count))); Point(ui, *stack.What); }
				ui.PopID();
				if (!stack.Empty() && (clicked || one)) { network.Withdraw(stack, one ? 1 : stack.What->MaxStack(), bag); m_NextList = 0.0f; }
			}
			ui.EndRow();
		}
		Pages(ui, m_KeptPage, pages);
		if (Button(ui, "ranger", "Store the bag", true))   // the belt stays
		{
			for (int slot = Inventory::kBelt; slot < bag.Slots(); ++slot) if (!bag.At(slot).Empty()) network.Store(bag, slot);
			m_NextList = 0.0f;
		}
		ui.Text("Click: a stack. Right click: one.", 13.0f, Craft::Faded());
		Craft::EndSheet(ui);
	}

	void Tabs(UI::Context& ui)
	{
		ui.BeginRow(8.0f);
		for (const bool making : { false, true })
		{
			UI::BoxStyle tab = Craft::Hollow(30.0f, making == m_Making);
			tab.Width = UI::Size::Fixed(96.0f);
			ui.PushID(making ? 1701 : 1700);
			if (ui.BeginButtonBox("onglet", tab).Clicked) { m_Making = making; m_NextList = 0.0f; }
			ui.Text(making ? "Craft" : "Storage", 15.0f, Ink());
			ui.EndBox();
			ui.PopID();
		}
		ui.EndRow();
	}

	void Search(UI::Context& ui, float width)
	{
		UI::InputTextOptions options;
		options.Placeholder = "Search...";
		options.Width = UI::Size::Fixed(width);
		options.MaxLength = 24;
		if (ui.InputText("##recherche", m_Search, options)) { m_NextList = 0.0f; m_KeptPage = 0; m_Page = 0; }
	}

	void Pages(UI::Context& ui, int& page, int pages) const
	{
		if (pages < 2) return;
		ui.BeginRow(8.0f);
		for (const int step : { -1, 1 })
		{
			ui.PushID(step + 1801);
			if (Craft::Button(ui, "page", step < 0 ? "<" : ">", true, 46.0f, Craft::Tone::Plain, 28.0f)) page = (page + step + pages) % pages;
			ui.PopID();
			if (step < 0) ui.Text(std::format("{} / {}", page + 1, pages), 13.0f, Ink());
		}
		ui.EndRow();
	}

	// What can be made here: the results, then the pile of the chosen one, as it is laid.
	// With a network, or chests around the station, out of what they hold too.
	void Workshop(UI::Context& ui, GameSession& session, Station station, StorageNetwork* network)
	{
		Inventory& bag = session.GetPlayer().Bag();
		const bool terminal = station == Station::Network;
		Craft::BeginSheet(ui, "atelier", terminal ? "Storage Terminal" : station == Station::Press ? "Crafting Table" : station == Station::Hearth ? "Furnace" : station == Station::Still ? "Brewing Pot" : station == Station::Pot ? "Cooking Pot" : station == Station::Trade ? "Trader" : station == Station::Barter ? session.HostName() : "Craft by hand", 242.0f);
		if (terminal) { Tabs(ui); Search(ui, 230.0f); }
		if (station == Station::Barter)
			if (const int left = session.HostUntilMore(); left > 0) ui.Text(std::format("Another deal after {} more trade{}", left, left > 1 ? "s" : ""), 13.0f, Craft::Faded());
		if (!terminal && network && network->Chests() > 0) ui.Text(std::format("With {} chest{} nearby", network->Chests(), network->Chests() > 1 ? "s" : ""), 13.0f, Craft::Faded());

		constexpr std::size_t kPerRow = 6;
		constexpr float kSmall = 37.0f;
		std::vector<const Recipe*> recipes = terminal ? network->Recipes(session.Recipes()) : session.Offers(station);
		if (terminal) std::erase_if(recipes, [&](const Recipe* recipe) { return !StorageNetwork::Matches(*recipe->Result, m_Search); });
		const auto can = [&](const Recipe& recipe) { return network ? network->CanMake(recipe, bag) : RecipeBook::CanMake(recipe, bag); };
		if (std::find(recipes.begin(), recipes.end(), m_Chosen) == recipes.end()) m_Chosen = recipes.empty() ? nullptr : recipes.front();
		// Four rows at a time, whatever there is to make.
		constexpr int kPerPage = int(kPerRow) * 4;
		const int pages = std::max(1, (int(recipes.size()) + kPerPage - 1) / kPerPage);
		m_Page = std::min(m_Page, pages - 1);
		const std::size_t end = std::min(recipes.size(), std::size_t((m_Page + 1) * kPerPage));
		for (std::size_t i = std::size_t(m_Page * kPerPage); i < end; ++i)
		{
			if (i % kPerRow == 0) ui.BeginRow(4.0f);
			ui.PushID(int(i) + 500);
			const Recipe& recipe = *recipes[i];
			const bool possible = can(recipe);
			UI::BoxStyle style = Craft::Hollow(kSmall, &recipe == m_Chosen);
			if (possible && &recipe != m_Chosen) { style.BorderColor = Craft::Leaf(); style.Background = UI::Color::Hex(0xDCE0B8); }
			if (ui.BeginButtonBox("recette", style).Clicked) m_Chosen = &recipe;
			ui.Image(Picture(*recipe.Result), { 26.0f, 26.0f });
			ui.EndBox();
			Label(ui, Facts::Sheet({ recipe.Result, 1 }));
			Point(ui, *recipe.Result);
			ui.PopID();
			if (i % kPerRow == kPerRow - 1 || i + 1 == end) ui.EndRow();
		}
		Pages(ui, m_Page, pages);

		if (m_Chosen)
		{
			ui.Text(std::format("{} x{}", m_Chosen->Result->Name(), m_Chosen->Count), 17.0f, Ink());
			for (std::size_t i = m_Chosen->Pile.size(); i-- > 0;)   // the top layer first
			{
				const Layer& layer = m_Chosen->Pile[i];
				const int carried = bag.CountOf(*layer.What) + (network ? network->CountOf(*layer.What) : 0);
				Bed(ui, int(i) + 700, *layer.What, layer.Count, carried);
			}
			// One, or as many as there is enough for: each deal with someone is on its own.
			const int most = station == Station::Barter ? 1 : network ? network->Times(*m_Chosen, bag) : RecipeBook::Times(*m_Chosen, [&](const Item& item) { return bag.CountOf(item); });
			int times = 0;
			ui.BeginRow(6.0f);
			if (Craft::Button(ui, "assembler", station == Station::Trade || station == Station::Barter ? "Trade" : "Craft", can(*m_Chosen), most > 1 ? 134.0f : 230.0f)) times = 1;
			if (most > 1 && Craft::Button(ui, "tout", std::format("All: {}", most * m_Chosen->Count), true, 90.0f, Craft::Tone::Plain)) times = most;
			ui.EndRow();
			for (; times > 0; --times)
			{
				if (!(network ? network->Make(*m_Chosen, bag) : RecipeBook::Make(*m_Chosen, bag))) break;   // no room for more
				session.Kept().Drop(*m_Chosen);
				if (!network && station == Station::Barter) session.Traded();
			}
		}
		Craft::EndSheet(ui);
	}

	static constexpr std::array<std::string_view, 6> kHeart = { ".##.##.", "#o#####", "#######", ".#####.", "..###..", "...#..." };
	static constexpr std::array<std::string_view, 6> kFlame = { "...#...", "..##...", ".##o#..", ".#ooo#.", ".#ooo#.", "..###.." };
	static constexpr std::array<std::string_view, 6> kBubble = { "..###..", ".#...#.", "#.o...#", "#.....#", ".#...#.", "..###.." };

	// What is left of something, as a pile of ten beds, and what it is: they go from the top.
	void Pile(UI::Context& ui, const char* id, float amount, UI::Color low, UI::Color high, std::span<const std::string_view> sign) const
	{
		UI::BoxStyle pile;
		pile.Gap = 3.0f;
		pile.CrossAlign = UI::Align::Center;
		ui.BeginBox(id, pile);
		UI::BoxStyle jar;
		jar.Pad = UI::Padding::All(2.0f);
		jar.Gap = 1.0f;
		jar.Background = Dark(0.80f);
		ui.BeginBox("lits", jar);
		for (int bed = 9; bed >= 0; --bed)
		{
			const float full = std::clamp(amount * 0.1f - float(bed), 0.0f, 1.0f);
			ui.PushID(bed);
			Craft::Fill(ui, "lit", Craft::Block(26.0f, 4.0f, UI::Color::Lerp(UI::Color::Hex(0x4A3128), UI::Color::Lerp(low, high, float(bed) / 9.0f), full)));
			ui.PopID();
		}
		ui.EndBox();
		const Craft::Ink1 inks[] = { { '#', high }, { 'o', Chalk() } };
		Craft::Dots(ui, "signe", sign, 2.0f, inks);
		ui.EndBox();
	}

	// Where the last blow came from.
	void Blow(UI::Context& ui, const Vitals& vitals) const
	{
		if (vitals.Hurting() > 0.0f)
		{
			UI::BoxStyle veil = Pinned(0.5f, 0.5f);
			const glm::vec2 size = Services()->Platform->ViewSize();
			veil.Width = UI::Size::Fixed(size.x);
			veil.Height = UI::Size::Fixed(size.y);
			veil.Background = UI::Color::Hex(0xC23B4E, vitals.Hurting() * 0.18f);
			ui.BeginBox("coup", veil);
			ui.EndBox();
			// A bar on the side the blow came from.
			const glm::vec2 side = Session()->GetPlayer().BlowSide();
			const float share[4] = { -side.x, side.x, side.y, -side.y };
			for (int i = 0; i < 4; ++i)
			{
				if (share[i] < 0.25f) continue;
				const bool upright = i < 2;
				UI::BoxStyle bar = Pinned(i == 0 ? 0.0f : i == 1 ? 1.0f : 0.5f, i == 2 ? 0.0f : i == 3 ? 1.0f : 0.5f);
				bar.Width = UI::Size::Fixed(upright ? 10.0f : size.x * 0.4f);
				bar.Height = UI::Size::Fixed(upright ? size.y * 0.5f : 10.0f);
				bar.Background = UI::Color::Hex(0xFF6A6A, share[i] * vitals.Hurting() * 0.9f);
				ui.PushID(i);
				ui.BeginBox("cote", bar);
				ui.EndBox();
				ui.PopID();
			}
		}
	}

	// The frame of what stands beside the bag. Close with Craft::EndSheet().
	void OpenPanel(UI::Context& ui, const std::string& title) const { Craft::BeginSheet(ui, "atelier", title, 242.0f); }

	// An item, how many of it, and how many are there.
	void Bed(UI::Context& ui, int id, const Item& item, int count, int carried)   // carried < 0: not said
	{
		UI::BoxStyle bed;
		bed.Dir = UI::Direction::Row;
		bed.CrossAlign = UI::Align::Center;
		bed.Gap = 8.0f;
		bed.Pad = UI::Padding::XY(8.0f, 3.0f);
		bed.Width = UI::Size::Fixed(242.0f);
		const bool enough = carried < 0 || carried >= count;
		bed.Background = enough ? UI::Color::Hex(0xDCE0B8) : UI::Color::Hex(0xE6BFA8);
		ui.PushID(id);
		ui.BeginBox("couche", bed);
		ui.Image(Picture(item), { 22.0f, 22.0f });
		ui.Text(std::format("{} {}", count, item.Name()), 15.0f, Ink());
		if (carried >= 0) ui.Text(std::format("({})", carried), 13.0f, enough ? Craft::Faded() : Coral());
		ui.EndBox();
		ui.PopID();
	}

	bool Button(UI::Context& ui, const char* id, const char* text, bool possible) const { return Craft::Button(ui, id, text, possible, 242.0f); }

	// One of the Tierfolk: what it asks, how far that is, and its thanks.
	void Talk(UI::Context& ui, GameSession& session)
	{
		static const char* const greetings[] = { "Mind the step.", "You came from up there?", "The fire is for everyone.", "My roof leaks. Yours too?", "We count beds, not years.", "Quiet day. Good day." };
		const Giver who = session.Talking();
		Errands& errands = session.Asked();
		Inventory& bag = session.GetPlayer().Bag();
		const Errands::Taken* taken = errands.Find(who);
		const Errand errand = errands.AskedBy(who);
		OpenPanel(ui, Errands::NameOf(who) + " of the Tierfolk");
		ui.Text(greetings[std::size_t(who.Who) % std::size(greetings)], 13.0f, Craft::Faded());
		ui.Text(session.Describe(errand), 14.0f, Ink());
		if (taken) ui.Text(std::format("{} of {}", errands.Progress(*taken, bag, session.Items()), errand.Count), 13.0f, Craft::Leaf());
		ui.Text("Reward", 13.0f, Craft::Faded());
		for (std::size_t i = 0; i < errand.Thanks.size(); ++i)
			if (const Item* item = session.Items().Find(errand.Thanks[i].Item)) Bed(ui, int(i) + 700, *item, errand.Thanks[i].Count, -1);
		if (!taken)
		{
			const bool room = int(errands.All().size()) < Errands::kMost;
			if (Button(ui, "accepter", room ? "I will do it" : "Three errands already", room)) errands.Take(who);
		}
		else
		{
			const bool done = errands.IsDone(*taken, bag, session.Items());
			if (Button(ui, "rendre", done ? "It is done" : "Not done yet", done)) session.FinishErrand();
			else if (!done && Craft::Button(ui, "renoncer", "Give it up", true, 242.0f, Craft::Tone::Plain)) errands.Drop(who);
		}
		Craft::EndSheet(ui);
	}

	// What is held, tempered once more.
	// All that is worn in the bag, the worst first; the one chosen, and what repairing it takes.
	void Mend(UI::Context& ui, GameSession& session, StorageNetwork& chests)
	{
		Inventory& bag = session.GetPlayer().Bag();
		OpenPanel(ui, "Grindstone");
		const std::vector<int> worn = Repairs::Worn(bag);
		if (worn.empty())
		{
			ui.Text("Nothing in your bag is worn.", 14.0f, Craft::Faded());
			Craft::EndSheet(ui);
			return;
		}
		if (std::find(worn.begin(), worn.end(), m_Mending) == worn.end()) m_Mending = worn.front();
		constexpr std::size_t kAcross = 5, kShown = 15;
		for (std::size_t row = 0; row < std::min(worn.size(), kShown); row += kAcross)
		{
			ui.BeginRow(4.0f);
			for (std::size_t i = row; i < std::min({ row + kAcross, worn.size(), kShown }); ++i)
			{
				ui.PushID(worn[i] + 3100);
				const bool clicked = Craft::BeginSlot(ui, "use", kSlot, worn[i] == m_Mending);
				Contents(ui, bag.At(worn[i]));
				ui.EndBox();
				Label(ui, Facts::Sheet(bag.At(worn[i])));
				ui.PopID();
				if (clicked) m_Mending = worn[i];
			}
			ui.EndRow();
		}
		const ItemStack stack = bag.At(m_Mending);
		const Repairs::Cost cost = Repairs::For(*stack.What, session.Recipes(), session.Items());
		const int whole = stack.Lifetime(), carried = cost.What ? bag.CountOf(*cost.What) + chests.CountOf(*cost.What) : 0;
		ui.Text(Facts::TitleOf(stack), 15.0f, Ink());
		ui.Text(std::format("Uses left {} > {} of {}", whole - stack.Wear, whole - Repairs::After(stack, cost), whole), 13.0f, Craft::Leaf());
		if (cost.What) Bed(ui, 3200, *cost.What, 1, carried);
		if (Button(ui, "reparer", "Repair", carried > 0) && Repairs::Do(bag, m_Mending, cost, &chests)) session.Repaired();
		Craft::EndSheet(ui);
	}

	void Temper(UI::Context& ui, GameSession& session)
	{
		Inventory& bag = session.GetPlayer().Bag();
		const ItemStack held = bag.Held();
		OpenPanel(ui, "Upgrade Stone");
		if (held.Empty() || held.What->Lifetime() == 0)
		{
			ui.Text("Hold a tool or a weapon, then come back.", 14.0f, Craft::Faded());
			Craft::EndSheet(ui);
			return;
		}
		ui.Text(Facts::TitleOf(held), 15.0f, Ink());
		if (held.Temper >= Tempering::kMost) ui.Text("It cannot be upgraded any further.", 13.0f, Craft::Faded());
		else
		{
			ItemStack after = held;
			++after.Temper;
			ui.Text(std::format("Power {:.0f}% > {:.0f}%", held.Power() * 100.0f, after.Power() * 100.0f), 13.0f, Craft::Leaf());
			ui.Text(std::format("Lasts {} > {}", held.Lifetime(), after.Lifetime()), 13.0f, Craft::Leaf());
			const Item& salt = *session.Items().Find(Tempering::Salt());
			const Item& plate = *session.Items().Find(Tempering::Plate());
			Bed(ui, 700, salt, Tempering::Salts(held.Temper), bag.CountOf(salt));
			Bed(ui, 701, plate, Tempering::Plates(held.Temper), bag.CountOf(plate));
			if (Button(ui, "tremper", "Upgrade", Tempering::CanTemper(bag, bag.Selected(), session.Items()))) { Tempering::Do(bag, bag.Selected(), session.Items()); session.Upgraded(); }
		}
		if (held.Set) ui.Text(std::format("{}: {}", held.Set->Name(), held.Set->Told()), 13.0f, Coral());
		const std::vector<const Rune*> runes = Rune::For(bag, bag.Selected());
		for (const Rune* rune : runes)
		{
			const bool chosen = Button(ui, rune->Key().c_str(), std::format("Set the {}", rune->Name()).c_str(), true);
			ui.SetTooltip(rune->Told());
			if (chosen && Rune::Set(bag, bag.Selected(), *rune)) session.Engraved();
		}
		if (runes.empty() && !held.Set && held.What->Kind() != Gear::None) ui.Text("It could hold a rune: they are made at the Crafting Table.", 13.0f, Craft::Faded());
		Craft::EndSheet(ui);
	}

	// The errands under way, in a corner.
	// The recipes kept in view: what they take, and how much of it there is.
	void Kept(UI::Context& ui, GameSession& session)
	{
		const std::vector<const Recipe*>& all = session.Kept().All();
		if (m_NextNeeds <= 0.0f || m_Needs.size() != all.size())   // not each frame: there may be many chests
		{
			m_NextNeeds = 0.4f;
			m_Needs.clear();
			for (const Recipe* recipe : all) m_Needs.push_back(session.NeedsOf(*recipe));
		}
		for (std::size_t i = 0; i < all.size(); ++i)
		{
			const bool ready = std::all_of(m_Needs[i].begin(), m_Needs[i].end(), [](const Reminders::Need& need) { return need.Met(); });
			UI::BoxStyle card;
			card.Gap = 3.0f;
			card.Pad = UI::Padding::XY(8.0f, 5.0f);
			card.Background = Craft::Paper(0.94f);
			card.BorderWidth = 3.0f;
			card.BorderColor = ready ? Craft::Leaf() : Craft::Wood();
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.CrossAlign = UI::Align::Center;
			row.Gap = 6.0f;
			ui.PushID(int(i) + 2400);
			ui.BeginBox("rappel", card);
			ui.BeginBox("quoi", row);
			ui.Image(Picture(*all[i]->Result), { 24.0f, 24.0f });
			ui.Text(all[i]->Result->Name(), 15.0f, Ink());
			if (const Item* station = session.Help().StationItem(all[i]->Where); ready && station)
			{
				ui.Text("at", 13.0f, Craft::Faded());
				ui.Image(Picture(*station), { 22.0f, 22.0f });
			}
			ui.EndBox();
			ui.BeginBox("besoins", row);
			for (const Reminders::Need& need : m_Needs[i])
			{
				ui.Image(Picture(*need.What), { 20.0f, 20.0f });
				ui.Text(std::format("{}/{}", std::min(need.Has, need.Wants), need.Wants), 13.0f, need.Met() ? Craft::Leaf() : Coral());
			}
			ui.EndBox();
			ui.EndBox();
			ui.PopID();
		}
	}

	void Duties(UI::Context& ui, GameSession& session)
	{
		const Errands& errands = session.Asked();
		const int next = session.Goals().Next(), waiting = session.Gifts().Waiting(session.Learnt());
		if (errands.All().empty() && next < 0 && waiting == 0 && session.Kept().All().empty()) return;
		UI::BoxStyle column = Pinned(0.0f, 0.0f);
		column.Offset = { 0.0f, 36.0f * float(session.GetPlayer().Drunk.All().size()) };
		column.Gap = 3.0f;
		ui.BeginBox("services", column);
		if (waiting > 0) Say(ui, waiting > 1 ? std::format("{} talents to choose  [K]", waiting) : std::string("A talent to choose  [K]"), 16.0f, UI::Color::Hex(0xB6E88A));
		if (next >= 0)
		{
			const Goal& goal = Journal::All()[std::size_t(next)];
			Say(ui, std::format("{}  [J]", goal.Title), 17.0f, Craft::Sand());
			if (goal.Chapter == 0) Say(ui, goal.Hint, 14.0f, Chalk());   // the first days show the way
		}
		for (const Errands::Taken& taken : errands.All())
		{
			const int progress = errands.Progress(taken, session.GetPlayer().Bag(), session.Items());
			const bool done = progress >= taken.What.Count;
			Say(ui, done ? "Go back to " + Errands::NameOf(taken.From) : taken.What.Count > 1 ? std::format("{} ({})", session.Describe(taken.What), progress) : session.Describe(taken.What), 14.0f, done ? UI::Color::Hex(0xB6E88A) : Chalk());
		}
		Kept(ui, session);
		ui.EndBox();
	}

	// The brews at work, and for how long.
	void Drunk(UI::Context& ui, GameSession& session)
	{
		if (session.GetPlayer().Drunk.All().empty()) return;
		UI::BoxStyle column = Pinned(0.0f, 0.0f);
		column.Gap = 6.0f;
		ui.BeginBox("breuvages", column);
		for (const Draughts::Draught& one : session.GetPlayer().Drunk.All())
		{
			ui.PushID(int(one.What->Id()) + 2000);
			UI::BoxStyle style;
			style.Dir = UI::Direction::Row;
			style.CrossAlign = UI::Align::Center;
			style.Gap = 8.0f;
			ui.BeginBox("breuvage", style);
			ui.Image(Picture(*one.What), { 24.0f, 24.0f });
			const int left = int(std::ceil(one.Left));
			Say(ui, std::format("{}:{:02}", left / 60, left % 60), 16.0f, Chalk());
			ui.EndBox();
			ui.PopID();
		}
		ui.EndBox();
	}

	// What was just learnt or found, and the great creature one faces.
	void Tidings(UI::Context& ui, GameSession& session) const
	{
		const CreatureKind* kind = nullptr;
		const Creature* great = session.Creatures().Great(&kind);
		if (!great) great = session.Creatures().Elite(session.GetPlayer().GetBody().Position, 18.0f, &kind);   // or a rare one near by
		const Siege& raid = session.Raid();
		if (raid.On()) great = nullptr;   // the hearth matters more
		if (great || raid.On())
		{
			UI::BoxStyle top = Pinned(0.5f, 0.0f);
			top.CrossAlign = UI::Align::Center;
			top.Gap = 4.0f;
			ui.BeginBox("colosse", top);
			const EliteTrait* trait = great ? great->Elite() : nullptr;
			const std::string what = raid.What() == "hearth" ? "Hearth" : "Front door";
			const float left = raid.On() ? raid.Hearth() : trait ? great->Left() : great->Greatness();
			Say(ui, raid.On() && raid.Wave() == 0 ? what + "   a raid is coming" : raid.On() ? std::format("{}   wave {} of {}   {} left", what, raid.Wave(), Siege::kWaves, raid.Left()) : trait ? trait->Name + ' ' + kind->Name : kind->Name, 20.0f, Craft::Sand());
			UI::BoxStyle row;
			row.Dir = UI::Direction::Row;
			row.Gap = 2.0f;
			row.Pad = UI::Padding::All(3.0f);
			row.Background = Craft::Wood();
			row.BorderWidth = 2.0f;
			row.BorderColor = Dark();
			ui.BeginBox("plaques", row);
			for (int i = 0; i < 20; ++i)   // as many plates as it has left
			{
				UI::BoxStyle plate;
				plate.Width = UI::Size::Fixed(14.0f);
				plate.Height = UI::Size::Fixed(9.0f);
				plate.Background = UI::Color::Lerp(UI::Color::Hex(0x4A3128), UI::Color::Hex(0xE2583A), std::clamp(left * 20.0f - float(i), 0.0f, 1.0f));
				ui.PushID(i);
				ui.BeginBox("plaque", plate);
				ui.EndBox();
				ui.PopID();
			}
			ui.EndBox();
			ui.EndBox();
		}
		if (session.NoticeAge() < 4.0f && !session.Notice().empty())
		{
			const float alpha = std::min(1.0f, (4.0f - session.NoticeAge()) * 1.5f);
			UI::BoxStyle note = Pinned(0.5f, 0.0f);
			note.Offset = { 0.0f, (great || raid.On() ? 60.0f : 8.0f) + m_Under };
			note.Pad = UI::Padding::XY(16.0f, 7.0f);
			note.Background = Craft::Paper(alpha);
			note.BorderWidth = 3.0f;
			note.BorderColor = Craft::Wood(alpha);
			ui.BeginBox("annonce", note);
			ui.Text(session.Notice(), 17.0f, Craft::Ink(alpha));
			ui.EndBox();
		}
	}

	// One of the places of what is worn. A click with something in hand puts it on, a click without takes it off.
	void WearPlace(UI::Context& ui, GameSession& session, Wardrobe::Place place)
	{
		Player& player = session.GetPlayer();
		const Item* carried = m_Carried >= 0 ? player.Bag().At(m_Carried).What : nullptr;
		ui.PushID(int(place) + 950);
		const bool clicked = ui.BeginButtonBox("tenue", Craft::Hollow(38.0f, carried && Wardrobe::Fits(place, *carried))).Clicked;   // lit: it goes here
		Worn(ui, Wardrobe::At(player, place).What, std::string(Wardrobe::Shadow(place)), 28.0f);
		ui.EndBox();
		Label(ui, Wardrobe::Told(player, place));
		ui.PopID();
		if (!clicked) return;
		const Wardrobe::Outcome outcome = carried ? Wardrobe::PutOn(player, place, m_Carried) : Wardrobe::TakeOff(player, place);
		if (carried && outcome == Wardrobe::Outcome::Done) m_Carried = -1;
		Tell(session, outcome);
	}

	static void Tell(GameSession& session, Wardrobe::Outcome outcome)
	{
		if (outcome == Wardrobe::Outcome::Twice) session.Tell("You already wear one");
		if (outcome == Wardrobe::Outcome::Full) session.Tell("Make some room in the bag first");
	}

	// The armour, a place for each part, and what it is worth.
	void Suit(UI::Context& ui, GameSession& session)
	{
		ui.BeginRow(7.0f);
		for (const Wardrobe::Place place : { Wardrobe::Place::Head, Wardrobe::Place::Legs, Wardrobe::Place::Feet }) WearPlace(ui, session, place);
		for (int i = 0; i < kCallings; ++i)   // what one is good at, and how far the next rank is
		{
			const Calling calling = static_cast<Calling>(i);
			UI::BoxStyle column;
			column.Gap = 3.0f;
			column.Pad = { i == 0 ? 6.0f : 0.0f, 0.0f, 0.0f, 0.0f };
			ui.PushID(i + 900);
			ui.BeginBox("voie", column);
			ui.Text(std::format("{} {}", Callings::Name(calling), session.Learnt().Rank(calling)), 14.0f, Ink());
			UI::BoxStyle groove = Craft::Block(70.0f, 7.0f, Craft::Shade());
			groove.BorderWidth = 1.0f;
			groove.BorderColor = Craft::Crease();
			ui.BeginBox("progres", groove);
			Craft::Fill(ui, "fait", Craft::Block(70.0f * session.Learnt().Progress(calling), 7.0f, i == 0 ? Craft::Teal() : i == 1 ? Coral() : Craft::Leaf()));
			ui.EndBox();
			ui.EndBox();
			ui.PopID();
		}
		ui.EndRow();
	}

	// The three callings and the mantle, over the bag.
	void Person(UI::Context& ui, GameSession& session)
	{
		ui.BeginRow(7.0f);
		const Player& player = session.GetPlayer();
		for (int i = 0; i < int(Wardrobe::Place::Head); ++i) WearPlace(ui, session, Wardrobe::Place(i));
		ui.Text(std::format("Protection {:.0f}%", 100.0f * player.Health().Warding), 15.0f, Ink());
		ui.EndRow();
		Suit(ui, session);
		if (const ArmourSet* set = Armour::Whole(player.Suit)) ui.Text(std::format("{} Set: {}", set->Name, set->Told), 14.0f, Craft::Leaf());
	}

	void Fainted(UI::Context& ui, float since) const
	{
		if (since > 6.0f) return;
		const float alpha = std::min(1.0f, (6.0f - since) * 0.7f);
		UI::BoxStyle panel = Pinned(0.5f, 0.3f);
		panel.Pad = UI::Padding::XY(26.0f, 14.0f);
		panel.CrossAlign = UI::Align::Center;
		panel.Gap = 4.0f;
		panel.Background = Craft::Paper(alpha);
		panel.BorderWidth = 4.0f;
		panel.BorderColor = Craft::Wood(alpha);
		ui.BeginBox("reveil", panel);
		ui.Text("You wake up at your camp", 24.0f, Craft::Coral(alpha));
		ui.Text("Half of the bag stayed where you fell: follow its mark to get it back.", 16.0f, Craft::Ink(alpha));
		ui.EndBox();
	}

	void Place(UI::Context& ui, GameSession& session) const
	{
		UI::BoxStyle corner = Pinned(0.0f, 1.0f);
		corner.Gap = 2.0f;
		ui.BeginBox("lieu", corner);
		Say(ui, session.BiomeName(), 18.0f, Chalk());
		Say(ui, std::format("Day {}, {}, {}", session.Day().Day, session.Day().Clock(), session.Sky().Name()), 15.0f, Chalk(0.85f));
		if (const Omen omen = session.Tonight(); omen != Omen::None) Say(ui, omen == Omen::Restless ? std::format("{}  {} / {}", Omens::Name(omen), std::min(session.Beaten(), GameSession::kToBeat), GameSession::kToBeat) : std::string(Omens::Name(omen)), 15.0f, Craft::Sand());
		if (m_Details || Services()->Likes.ShowsFps) Say(ui, std::format("{:.0f} fps", m_Fps), 14.0f, Chalk());
		if (m_Details)
		{
			const VoxelStats stats = Services()->Renderer->Stats();
			const glm::vec3 at = session.GetPlayer().GetBody().Position;
			Say(ui, std::format("{:.1f}  {:.1f}  {:.1f}", at.x, at.y, at.z), 14.0f, Chalk());
			Say(ui, std::format("{} sections, {} draws, {}k triangles, {} MB", stats.Sections, stats.Drawn, stats.Triangles / 1000, stats.Bytes >> 20), 14.0f, Chalk());
			Say(ui, std::format("{} creatures", session.Creatures().Count()), 14.0f, Chalk());
			Say(ui, std::format("{} jobs waiting", session.Streamer().Waiting()), 14.0f, Chalk());
		}
		ui.EndBox();
	}

	std::unordered_map<ItemId, std::uint32_t> m_Pictures;
	const Item* m_LastHeld = nullptr;
	const Recipe* m_Chosen = nullptr;
	int m_Page = 0;   // of what can be made
	float m_NameTime = 0.0f;
	int m_Carried = -1;
	int m_Mending = -1;   // the slot chosen at a Grindstone
	std::vector<StorageNetwork::Entry> m_Kept;   // what the network holds, as listed a moment ago
	const Item* m_Pointed = nullptr;    // under the mouse, in the bag and beside
	const Item* m_Subject = nullptr;    // of the guide
	std::vector<const Item*> m_Before;  // those read before it
	std::string m_Sought;
	int m_SoughtPage = 0, m_Way = 0, m_UsedPage = 0;
	bool m_Guided = false;
	float m_Under = 0.0f;               // the height taken by the name of what one looks at
	std::map<std::string, std::uint32_t> m_Drawings;
	std::string m_Search, m_Note;
	bool m_Writing = false;
	int m_WayPage = 0;
	float m_NextList = 0.0f;
	int m_KeptPage = 0;
	bool m_Making = false;
	bool m_Details = false;
	float m_Fps = 60.0f;
	int m_Of = -1;   // which opening of a world all this is about
};

TNGINE_SCRIPT(HudScript)
