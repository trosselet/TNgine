#include "SceneRuntime.h"
#include <Core/Utils/Profiler.h>

#include <unordered_set>

#include <Scene/Animation.h>
#include <Scene/ModelAnimator.h>
#include <Scene/Movement.h>
#include <Scene/Particles.h>

namespace TNgine
{
	void SceneRuntime::Begin(Scene& scene, AudioEngine& audio)
	{
		m_Physics.Reset();
		Particles::RestartAll(scene);
		ModelAnimator::Begin(scene);
		Movement::Begin(scene);
		// Agents walk on a grid baked from the level now (sized for the first agent's character).
		m_Navigation = {};
		if (!scene.View<NavAgentComponent>().empty())
		{
			TNGINE_PROFILE("Navigation bake");
			Navigation::BakeSettings settings;
			for (auto [handle, agent] : scene.View<NavAgentComponent>().each())
			{
				if (const auto* controller = scene.Wrap(handle).TryGetComponent<CharacterControllerComponent>())
				{
					settings.AgentRadius = controller->Radius;
					settings.AgentHeight = controller->Height;
					settings.MaxSlope = controller->SlopeLimit;
					settings.StepHeight = controller->StepOffset;
				}
				break;
			}
			m_Navigation = Navigation::Bake(scene, settings);
		}
		Animation::StartAll(scene);
		audio.GetMixer().StopAll();
		m_SourceVoices.clear();
	}

	void SceneRuntime::End(Scene& /*scene*/, AudioEngine& audio)
	{
		audio.GetMixer().StopAll();
		m_SourceVoices.clear();
		m_Physics.Reset();
	}

	void SceneRuntime::Simulate(Scene& scene, ScriptEngine& scripts, float dt)
	{
		{
			TNGINE_PROFILE("Animation");
			Animation::Update(scene, dt);                           // keyframed transforms first: physics and scripts see them
			ModelAnimator::Update(scene, dt);                       // imported clips (skeletons, doors...)
		}
		{
			TNGINE_PROFILE("Physics");
			m_Physics.Step(scene, dt);
		}
		{
			TNGINE_PROFILE("Scripts");
			scripts.DispatchCollisions(scene, m_Physics.GetEvents());
			scripts.DispatchAnimationEvents(scene);
			scripts.Update(scene, dt);
			Physics::InvalidateColliders(scene);   // scripts move things: the next query sees them
		}
		if (m_Navigation.IsValid())
		{
			TNGINE_PROFILE("Navigation");
			Navigation::UpdateAgents(scene, m_Navigation, dt);   // after the scripts: a destination set this frame is used now
			Physics::InvalidateColliders(scene);
		}
		{
			TNGINE_PROFILE("Movement");
			Movement::Update(scene, dt);               // rotating, projectiles, trails
			ModelAnimator::ApplyIK(scene, dt);         // feet on the ground where the characters ended up
			Movement::UpdateSpringArms(scene, dt);     // last: the cameras follow where things ended up
		}
	}

	void SceneRuntime::UpdateParticles(Scene& scene, float dt)
	{
		TNGINE_PROFILE("Particles");
		Particles::Update(scene, dt);
	}

	bool SceneRuntime::ListenFromCamera(Scene& scene, AudioMixer& mixer)
	{
		Entity camera = scene.GetPrimaryCamera();
		if (!camera) return false;
		const glm::mat4 world = scene.GetWorldMatrix(camera);
		mixer.SetListener(glm::vec3(world[3]), -glm::normalize(glm::vec3(world[2])), glm::normalize(glm::vec3(world[1])));
		return true;
	}

	AudioVoiceId SceneRuntime::PlaySource(Entity entity, AudioEngine& audio, float volume)
	{
		const auto* source = entity.IsValid() ? entity.TryGetComponent<AudioSourceComponent>() : nullptr;
		if (!source || source->Clip.empty()) return 0;
		AudioPlayParams params;
		params.Volume = source->Volume * volume;
		params.Pitch = source->Pitch;
		params.Loop = source->Loop;
		params.Spatial = source->Spatial;
		params.Position = entity.GetScene()->GetWorldPosition(entity);
		params.MinDistance = source->MinDistance;
		params.MaxDistance = source->MaxDistance;
		params.LowPass = source->LowPass;
		params.Reverb = source->Reverb;
		params.HighPass = source->HighPass;
		params.Echo = source->Echo;
		return audio.Play(source->Clip, params);
	}

	bool SceneRuntime::UpdateAudio(Scene& scene, AudioEngine& audio)
	{
		TNGINE_PROFILE("Audio");
		AudioMixer& mixer = audio.GetMixer();
		const bool listening = ListenFromCamera(scene, mixer);
		const SceneEnvironment& environment = scene.GetEnvironment();
		mixer.SetReverb(environment.ReverbRoom, environment.ReverbDamping);
		mixer.SetEcho(environment.EchoDelay, environment.EchoFeedback);
		mixer.SetEqualizer(environment.EqualizerLow, environment.EqualizerMid, environment.EqualizerHigh);

		std::unordered_set<uint64> present;
		for (auto [handle, source] : scene.View<AudioSourceComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) continue;
			const uint64 id = entity.GetUUID();
			present.insert(id);
			const glm::vec3 where = scene.GetWorldPosition(entity);
			auto it = m_SourceVoices.find(id);
			if (it == m_SourceVoices.end())
			{
				AudioVoiceId voice = 0;
				if (source.PlayOnStart && !source.Clip.empty()) voice = PlaySource(entity, audio);
				m_SourceVoices[id] = voice;
			}
			else if (it->second)
			{
				mixer.SetPosition(it->second, where);
				mixer.SetVolume(it->second, source.Volume);
				mixer.SetPitch(it->second, source.Pitch);
				mixer.SetLowPass(it->second, source.LowPass);
				mixer.SetReverbSend(it->second, source.Reverb);
				mixer.SetHighPass(it->second, source.HighPass);
				mixer.SetEchoSend(it->second, source.Echo);
			}
		}
		// Destroyed or switched off: their sound stops.
		for (auto it = m_SourceVoices.begin(); it != m_SourceVoices.end();)
		{
			if (present.count(it->first)) { ++it; continue; }
			if (it->second) mixer.Stop(it->second);
			it = m_SourceVoices.erase(it);
		}
		return listening;
	}
}
