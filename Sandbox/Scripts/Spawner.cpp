#include <random>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Press E to drop a crate: a copy of the Crate prefab (Content/Assets/Prefabs/Crate.tprefab,
// edit it in the editor and save it again), which runs its own Falling script.
class Spawner : public Script
{
public:
	float SpawnHeight = 7.0f;

	void OnFields(ScriptFields& fields) override
	{
		fields.Float("Spawn height", SpawnHeight, 0.0f, 30.0f);
	}

	void OnUpdate(float /*dt*/) override
	{
		if (!KeyDown(Key::E))
		{
			return;
		}

		std::uniform_real_distribution<float> area(-4.0f, 4.0f);
		std::uniform_real_distribution<float> tint(0.3f, 1.0f);

		Entity crate = SpawnPrefab("Prefabs://Crate.tprefab", { area(m_Random), SpawnHeight, area(m_Random) });
		if (auto* renderer = crate ? crate.TryGetComponent<MeshRendererComponent>() : nullptr)
		{
			renderer->Color = { tint(m_Random), tint(m_Random), tint(m_Random), 1.0f };   // each crate its own colour
		}
	}

private:
	std::mt19937 m_Random{ std::random_device{}() };
};

TNGINE_SCRIPT(Spawner)
