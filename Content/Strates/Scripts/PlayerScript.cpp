#include "PlayerScript.h"

#include <algorithm>
#include <cmath>

#include "MenuScript.h"
#include "WorldScript.h"

using namespace TNgine;

void PlayerScript::OnUpdate(float dt)
{
	m_Intent = {};
	Strates::GameServices* services = Services();
	Strates::GameSession* session = Session();
	if (!services || !session) return;
	if (const int opened = GetScript<WorldScript>(Find("Monde"))->Opened(); opened != m_Of)
	{
		m_Of = opened;
		m_BagOpen = m_MapOpen = m_JournalOpen = m_TalentsOpen = m_Typing = false;
	}
	if (services->Options.Tour) { m_Intent = Tour(dt); return; }
	Strates::IGamePlatform& platform = *services->Platform;
	Strates::Inventory& bag = session->GetPlayer().Bag();

	const Entity menuEntity = Find("Menu");
	MenuScript* menu = menuEntity ? GetScript<MenuScript>(menuEntity) : nullptr;
	if (menu && menu->IsOpen()) { m_Released = false; return; }   // it has the mouse and the keys

	if (const Strates::Station opened = session->GetPlayer().TakeOpened(); opened != Strates::Station::Hand) { m_Station = opened; m_OpenedAt = session->GetPlayer().OpenedAt(); m_BagOpen = true; }

	// ---- Who has the mouse: the game, the bag, or the menu ----
	if (!m_Typing && KeyDown(Key::G) && !IsTalentsOpen())
	{
		if (IsGuideOpen()) { m_GuideOpen = false; m_BagOpen = !m_GuideAlone; }
		else { m_GuideAlone = !m_BagOpen; m_GuideOpen = m_BagOpen = true; }
	}
	if (!m_Typing && (KeyDown(Key::E) || KeyDown(Key::Tab))) { m_BagOpen = !m_BagOpen; }
	if (!m_Typing && KeyDown(Key::K)) { m_GuideOpen = false; m_TalentsOpen = !IsTalentsOpen(); m_BagOpen = m_TalentsOpen; m_Station = Strates::Station::Hand; }
	if (!m_BagOpen) m_TalentsOpen = m_GuideOpen = false;
	if (!m_Typing && (KeyDown(Key::M) || KeyDown(Key::Semicolon))) { m_MapOpen = !m_MapOpen; m_JournalOpen = false; }   // the M of every keyboard
	if (!m_Typing && KeyDown(Key::J))
	{
		m_JournalOpen = !m_JournalOpen;
		if (const int next = session->Goals().Next(-1); next >= 0) m_Chapter = Strates::Journal::All()[std::size_t(next)].Chapter;
	}
	if (KeyDown(Key::Escape) && m_JournalOpen && !m_BagOpen) m_JournalOpen = false;
	else if (KeyDown(Key::Escape))
	{
		if (IsGuideOpen() && !m_GuideAlone) m_GuideOpen = false;
		else if (m_BagOpen) m_BagOpen = false;
		else if (m_MapOpen) m_MapOpen = false;
		else if (menu) { menu->Pause(); return; }
	}
	if (!m_BagOpen) m_Station = Strates::Station::Hand;
	const bool playing = !m_BagOpen;
	if (!playing) m_Released = false;
	else if (!platform.ButtonHeld(0) && !platform.ButtonHeld(1)) m_Released = true;
	const bool reading = IsMapOpen();   // the mouse is on the map; one can still walk
	if (reading) m_Released = false;
	if (platform.IsCursorCaptured() != (playing && !reading)) platform.CaptureCursor(playing && !reading);
	if (!playing) return;

	// ---- Moves (the four keys of the left hand, whatever the keyboard: WASD or ZQSD) ----
	m_Intent.Walk = { Axis("Horizontal"), Axis("Vertical") };
	m_Intent.Jump = KeyHeld(Key::Space) || Action("Jump");
	m_Intent.Dive = KeyHeld(Key::LeftControl);
	m_Intent.Run = KeyHeld(Key::LeftShift);
	m_Intent.ToggleFlight = KeyDown(Key::F);
	if (KeyDown(Key::N))
	{
		services->Likes.ShowsMap = !services->Likes.ShowsMap;
		services->Likes.Save(platform.SettingsFile());
	}
	if (KeyDown(Key::L)) session->ToggleDangers();
	if (KeyDown(Key::F5)) session->SetLook(static_cast<Strates::Look>((static_cast<int>(session->LooksFrom()) + 1) % 3));
	if (reading)
	{
		if (const float wheel = platform.Wheel(); wheel != 0.0f) m_MapZoom = std::clamp(m_MapZoom + (wheel > 0.0f ? -1 : 1), 0, 2);
		return;
	}
	m_Intent.Turn = -platform.MouseMove() * 0.0022f * MouseSpeed * services->Likes.MouseSpeed;
	if (services->Likes.TurnedMouse) m_Intent.Turn.y = -m_Intent.Turn.y;

	// ---- Hands ----
	m_Intent.Break = platform.ButtonHeld(0) && m_Released;
	m_Intent.Use = platform.ButtonHeld(1) && m_Released;
	m_Intent.Pick = platform.ButtonPressed(2);
	m_Intent.Suit = KeyDown(Key::R);
	if (IsJournalOpen())   // the wheel and the numbers turn its pages
	{
		if (const float wheel = platform.Wheel(); wheel != 0.0f) m_Chapter = (m_Chapter + (wheel > 0.0f ? Strates::Journal::kChapters - 1 : 1)) % Strates::Journal::kChapters;
		for (int i = 0; i < Strates::Journal::kChapters; ++i)
			if (KeyDown(static_cast<Key>(static_cast<int>(Key::D1) + i))) m_Chapter = i;
		return;
	}
	if (const float wheel = platform.Wheel(); wheel != 0.0f) bag.Select(bag.Selected() + (wheel > 0.0f ? -1 : 1));
	for (int i = 0; i < Strates::Inventory::kBelt; ++i)
		if (KeyDown(static_cast<Key>(static_cast<int>(Key::D1) + i))) bag.Select(i);
}

Strates::PlayerIntent PlayerScript::Tour(float dt)
{
	// Over the hills and turning: new land all the time, the heaviest the game gets.
	Strates::PlayerIntent intent;
	Strates::Player& player = Session()->GetPlayer();
	const glm::vec3 at = player.GetBody().Position;
	m_TourTime += dt;
	if (!player.Flying) intent.ToggleFlight = true;
	intent.Walk = { 0.0f, 0.75f };
	intent.Turn.x = std::sin(m_TourTime * 0.35f) * 0.45f * dt;
	intent.Turn.y = (-0.22f - player.Pitch) * dt;
	int ground = Strates::kWorldHeight - 1;
	while (ground > Strates::kSeaLevel && Session()->GetWorld().GetBlock({ int(std::floor(at.x)), ground, int(std::floor(at.z)) }) == Strates::kAir) --ground;
	intent.Jump = at.y < float(ground) + 12.0f;
	intent.Dive = at.y > float(ground) + 20.0f;
	return intent;
}

TNGINE_SCRIPT(PlayerScript)
