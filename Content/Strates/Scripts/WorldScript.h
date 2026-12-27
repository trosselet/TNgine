#pragma once

#include <memory>

#include "StratesScript.h"

// Owns the game being played: opens the world when the scene starts, moves it on every frame with what
// PlayerScript asks for, saves it when the scene stops.
class WorldScript final : public StratesScript
{
public:
	void OnCreate() override;
	void OnUpdate(float dt) override;
	void OnDestroy() override { m_Session.reset(); }

	Strates::GameSession* Current() const { return m_Session.get(); }
	bool IsLoading() const { return m_Loading; }

private:
	std::unique_ptr<Strates::GameSession> m_Session;
	bool m_Loading = true;
};
