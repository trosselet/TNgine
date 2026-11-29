#include <ScriptAPI/Script.h>

using namespace TNgine;

// Spins the entity around its Y axis.
// Try it: change Speed while the Sandbox runs and save. The module recompiles and reloads live.
class Rotator : public Script
{
public:
	float Speed = 0.8f;

	void OnUpdate(float dt) override
	{
		Transform().Rotation.y += Speed * dt;
	}
};

TNGINE_SCRIPT(Rotator)
