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

	// Both happen a little later, once the menu has had the time to say so.
	void Open(const std::string& world, std::uint32_t seed = 0);
	void Close();
	bool IsOpening() const { return m_Asked == Asked::Open; }
	int Opened() const { return m_Opened; }   // how many times a world was opened: another number, another session

	Strates::GameSession* Current() const { return m_Session.get(); }
	bool IsLoading() const { return m_Loading; }

private:
	void Begin();
	enum class Asked { Nothing, Open, Close };

	Asked m_Asked = Asked::Nothing;
	int m_Frames = 0;   // to wait before doing it
	int m_Opened = 0;
	std::unique_ptr<Strates::GameSession> m_Session;
	bool m_Loading = true;
};
