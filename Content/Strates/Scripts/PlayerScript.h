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
	void ShowBag(bool open) { m_BagOpen = open; }

private:
	Strates::PlayerIntent Tour(float dt);

	Strates::PlayerIntent m_Intent;
	bool m_BagOpen = false, m_Free = false;   // m_Free: the cursor was let go (Escape)
	float m_TourTime = 0.0f;
};
