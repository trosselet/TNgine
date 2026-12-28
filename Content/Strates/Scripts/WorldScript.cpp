#include "WorldScript.h"

#include <utility>

#include "MenuScript.h"
#include "PlayerScript.h"

using namespace TNgine;

Strates::GameSession* StratesScript::Session() const
{
	const Entity world = Find("Monde");
	const WorldScript* script = world ? GetScript<WorldScript>(world) : nullptr;
	return script ? script->Current() : nullptr;
}

void WorldScript::OnCreate()
{
	const Strates::GameServices* services = Services();
	if (!services)
	{
		LogError("Strates needs its own executable (Strates.exe): this program does not lend it a renderer");
		return;
	}
	if (!services->Options.World.empty()) Begin();
}

void WorldScript::Begin()
{
	Strates::GameServices* services = Services();
	if (services->Options.ViewDistance == 0) services->Options.ViewDistance = services->Likes.ViewDistance;
	m_Loading = true;
	++m_Opened;
	m_Session = std::make_unique<Strates::GameSession>(*services->Renderer, services->Options, services->Platform->SaveFolder(), services->Sounds);
	Log("world \"{}\" opened, {} kinds of blocks", services->Options.World, m_Session->Blocks().Count());
}

void WorldScript::Open(const std::string& world, std::uint32_t seed)
{
	Strates::GameServices* services = Services();
	services->Options.World = world;
	services->Options.Seed = seed;
	services->Options.ViewDistance = services->Likes.ViewDistance;
	m_Asked = Asked::Open;
	m_Frames = 2;
}

void WorldScript::Close()
{
	m_Asked = Asked::Close;
	m_Frames = 2;
}

void WorldScript::OnUpdate(float dt)
{
	if (m_Asked != Asked::Nothing && --m_Frames <= 0)
	{
		const Asked asked = std::exchange(m_Asked, Asked::Nothing);
		m_Session.reset();   // saves it
		Services()->Renderer->Clear();
		if (asked == Asked::Open) Begin();
	}
	if (!m_Session) return;
	const Entity player = Find("Joueur");
	const PlayerScript* controls = player ? GetScript<PlayerScript>(player) : nullptr;
	const Entity menu = Find("Menu");
	const bool paused = menu && GetScript<MenuScript>(menu)->IsOpen();   // nothing moves meanwhile
	if (!paused || m_Loading) m_Loading = !m_Session->Update(controls && !paused ? controls->Intent() : Strates::PlayerIntent{}, dt);

	Services()->Renderer->SetView(m_Session->View(glm::radians(Services()->Likes.FieldOfView)));
	player.GetTransform().Position = m_Session->GetPlayer().Eye();   // the engine's ears (3D sounds) follow
	player.GetTransform().Rotation = { m_Session->GetPlayer().Pitch, m_Session->GetPlayer().Yaw, 0.0f };
}

TNGINE_SCRIPT(WorldScript)
