#include <cmath>

#include <ScriptAPI/Script.h>

using namespace TNgine;

// Spins the entity around its Y axis.
// Try it: change Speed while the Sandbox runs and save. The module recompiles and reloads live.
class Rotator : public Script
{
public:
	float Speed = 0.8f;

	void OnFields(ScriptFields& fields) override
	{
		fields.Float("Speed", Speed, -10.0f, 10.0f);
	}

	void OnUpdate(float dt) override
	{
		// Keep the angle within one turn: an ever-growing float loses precision and freezes.
		float& angle = Transform().Rotation.y;
		angle = std::remainder(angle + Speed * dt, 6.2831853f);
	}
};

TNGINE_SCRIPT(Rotator)
