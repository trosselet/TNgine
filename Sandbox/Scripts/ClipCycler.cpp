#include <ScriptAPI/Script.h>

using namespace TNgine;

// Goes through an imported model's clips one after another, blending each into the next
// (AnimatorComponent::CrossFade). Put it on the model's root, next to its Animator.
class ClipCycler : public Script
{
public:
	float Interval = 3.0f;     // seconds on each clip
	float Fade = 0.6f;         // seconds of blending between two clips

	void OnUpdate(float dt) override
	{
		auto* animator = TryGet<AnimatorComponent>();
		if (!animator || !animator->Clips || animator->Clips->size() < 2) return;
		m_Elapsed += dt;
		if (m_Elapsed < Interval) return;
		m_Elapsed = 0.0f;
		const auto& clips = *animator->Clips;
		size_t current = 0;
		for (size_t i = 0; i < clips.size(); ++i)
		{
			if (clips[i].Name == animator->Clip) current = i;
		}
		animator->CrossFade(clips[(current + 1) % clips.size()].Name, Fade);
	}

	void OnSaveState(ScriptState& state) override { state.SetFloat("elapsed", m_Elapsed); }
	void OnHotReload(const ScriptState& state) override { m_Elapsed = state.GetFloat("elapsed", 0.0f); }

private:
	float m_Elapsed = 0.0f;
};

TNGINE_SCRIPT(ClipCycler)
