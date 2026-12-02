#ifndef SCENE_RUNTIME_H__INCLUDED
#define SCENE_RUNTIME_H__INCLUDED

#include <unordered_map>

#include <Audio/AudioEngine.h>
#include <Scene/Navigation.h>
#include <Scene/Physics.h>
#include <Scene/Scene.h>
#include <Scripting/ScriptEngine.h>

namespace TNgine
{
	// What runs a scene as a game, shared by the editor's play mode and the standalone player:
	// keyframe animations, physics and its contact events, scripts, particles, audio sources.
	//
	//   runtime.Begin(scene, audio);                   // the game starts
	//   runtime.Simulate(scene, scripts, dt);          // every frame
	//   runtime.UpdateParticles(scene, dt);
	//   runtime.UpdateAudio(scene, audio);
	//   runtime.End(scene, audio);                     // the game stops (or the level changes)
	class SceneRuntime
	{
	public:
		// From the start: no contacts, effects and animations restarted, no sounds.
		void Begin(Scene& scene, AudioEngine& audio);
		void End(Scene& scene, AudioEngine& audio);

		// One game frame: animations, physics (fixed steps) and its events, then the scripts.
		void Simulate(Scene& scene, ScriptEngine& scripts, float dt);
		void UpdateParticles(Scene& scene, float dt);
		// Audio sources start (once per session, again when re-activated), follow their entity and
		// stop when it goes; the listener is the primary camera (false when there is none).
		bool UpdateAudio(Scene& scene, AudioEngine& audio);

		// Plays an entity's Audio Source once where it stands, with all its settings (volume scaled).
		static AudioVoiceId PlaySource(Entity entity, AudioEngine& audio, float volume = 1.0f);

		// Sets the listener from the scene's primary camera; false without one.
		static bool ListenFromCamera(Scene& scene, AudioMixer& mixer);

		Physics::PhysicsWorld& GetPhysics() { return m_Physics; }
		// The walkable grid baked when the game started (only when the scene has NavAgents).
		const Navigation::NavGrid& GetNavigation() const { return m_Navigation; }

	private:
		Physics::PhysicsWorld m_Physics;
		Navigation::NavGrid m_Navigation;
		std::unordered_map<uint64, AudioVoiceId> m_SourceVoices;
	};
}

#endif // !SCENE_RUNTIME_H__INCLUDED
