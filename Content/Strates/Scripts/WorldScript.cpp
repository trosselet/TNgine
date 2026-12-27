#include "WorldScript.h"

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
	m_Session = std::make_unique<Strates::GameSession>(*services->Renderer, services->Options, services->Platform->SaveFolder(), services->Sounds);
	Log("world \"{}\" opened, {} kinds of blocks", services->Options.World, m_Session->Blocks().Count());
}

void WorldScript::OnUpdate(float dt)
{
	if (!m_Session) return;
	const Entity player = Find("Joueur");
	const PlayerScript* controls = player ? GetScript<PlayerScript>(player) : nullptr;
	m_Loading = !m_Session->Update(controls ? controls->Intent() : Strates::PlayerIntent{}, dt);

	const float fov = player.HasComponent<CameraComponent>() ? player.GetComponent<CameraComponent>().FovY : 1.2f;
	Services()->Renderer->SetView(m_Session->View(fov));
	player.GetTransform().Position = m_Session->GetPlayer().Eye();   // the engine's ears (3D sounds) follow
	player.GetTransform().Rotation = { m_Session->GetPlayer().Pitch, m_Session->GetPlayer().Yaw, 0.0f };
}

TNGINE_SCRIPT(WorldScript)
