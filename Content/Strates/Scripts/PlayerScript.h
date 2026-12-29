#pragma once

#include "StratesScript.h"

// Turns the keyboard, the mouse and the gamepad into what the player asks for.
class PlayerScript final : public StratesScript
{
public:
	TNGINE_FIELD(Range(0.2f, 4)) float MouseSpeed = 1.0f;

	void OnUpdate(float dt) override;

	const Strates::PlayerIntent& Intent() const { return m_Intent; }
	bool IsBagOpen() const { return m_BagOpen; }
	bool IsTalentsOpen() const { return m_BagOpen && m_TalentsOpen; }   // in the place of the bag
	bool IsGuideOpen() const { return m_BagOpen && m_GuideOpen; }       // over the bag
	bool IsMapOpen() const { return m_MapOpen && !m_BagOpen; }
	int MapZoom() const { return m_MapZoom; }   // 0: near, 1, 2: twice as far each time
	bool IsJournalOpen() const { return m_JournalOpen && !m_BagOpen; }
	int Chapter() const { return m_Chapter; }   // of the journal
	Strates::Station OpenStation() const { return m_Station; }   // what the bag was opened at
	const glm::ivec3& OpenedAt() const { return m_OpenedAt; }
	void CloseBag() { m_BagOpen = m_Typing = false; }
	void SetTyping(bool typing) { m_Typing = typing; }   // letters are for a text field

private:
	Strates::PlayerIntent Tour(float dt);

	Strates::PlayerIntent m_Intent;
	Strates::Station m_Station = Strates::Station::Hand;
	glm::ivec3 m_OpenedAt{ 0 };
	bool m_MapOpen = false, m_JournalOpen = false, m_TalentsOpen = false;
	bool m_GuideOpen = false, m_GuideAlone = false;   // alone: closing it goes back to the game, not to the bag
	bool m_Typing = false;
	bool m_BagOpen = false;
	bool m_Released = true;   // since the mouse came back to the game: the click that closed a menu breaks nothing
	int m_Of = -1;   // the opening of a world all this is about
	int m_Chapter = 0, m_MapZoom = 0;
	float m_TourTime = 0.0f;
};
