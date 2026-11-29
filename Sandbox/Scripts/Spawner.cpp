#include <random>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Press E to drop a crate. Each crate runs its own Falling script.
class Spawner : public Script
{
public:
	float SpawnHeight = 7.0f;

	void OnUpdate(float /*dt*/) override
	{
		if (!KeyDown(Key::E))
		{
			return;
		}

		std::uniform_real_distribution<float> area(-4.0f, 4.0f);
		std::uniform_real_distribution<float> tint(0.3f, 1.0f);

		Entity crate = Spawn("cube", "Crate", { area(m_Random), SpawnHeight, area(m_Random) });
		crate.GetTransform().Scale = glm::vec3(0.45f);
		crate.GetComponent<MeshRendererComponent>().Color = { tint(m_Random), tint(m_Random), tint(m_Random), 1.0f };
		AttachScript(crate, "Falling");
	}

private:
	std::mt19937 m_Random{ std::random_device{}() };
};

TNGINE_SCRIPT(Spawner)
