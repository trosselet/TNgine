# C++ scripting

Gameplay code lives in **scripts**: C++ classes compiled into a shared library (`SandboxScripts.dll` / `.so` / `.dylib`) that the engine loads at runtime.

## Writing a script

```cpp
#include <ScriptAPI/Script.h>
using namespace TNgine;

class Rotator : public Script
{
public:
    float Speed = 0.8f;

    void OnUpdate(float dt) override
    {
        Transform().Rotation.y += Speed * dt;
    }
};

TNGINE_SCRIPT(Rotator)   // registered under its class name
```

Attach it to an entity (from the game or from another script):

```cpp
entity.AddComponent<ScriptComponent>("Rotator");   // game code
AttachScript(entity, "Rotator");                    // inside a script
```

Every `.cpp` in this folder is part of the module. `Module.cpp` holds the single `TNGINE_SCRIPT_MODULE()`.

## Live coding (hot reload)

While the game runs, **save a script file**:

1. The engine rebuilds the module in the background (`cmake --build ... --target SandboxScripts`), and the HUD shows "Compiling scripts...".
2. If the build succeeds, the library is swapped without restarting. The scene, the entities and their components are untouched.
3. If the build fails, the compiler errors are shown in the Scene window and logged, and the previous code keeps running.

Building the `SandboxScripts` target from your IDE is also detected and reloaded. With Visual Studio, every build writes a uniquely named PDB, so you can recompile while the debugger is attached.

**What survives a reload:**
- Everything in components survives (transforms, colours, ...).
- A script's own member variables are recreated. To keep some, write them in `OnSaveState` and read them back in `OnHotReload`:

```cpp
void OnSaveState(ScriptState& state) override { state.SetFloat("velocity", m_Velocity); }
void OnHotReload(const ScriptState& state) override { m_Velocity = state.GetFloat("velocity"); }
```

By default `OnHotReload` calls `OnCreate`.

## Script API

| Lifecycle | |
|-----------|-|
| `OnCreate()` | once, when the script starts on its entity |
| `OnUpdate(float dt)` | every frame |
| `OnDestroy()` | entity destroyed or script removed |
| `OnSaveState(ScriptState&)` / `OnHotReload(const ScriptState&)` | hot reload, see above |
| `OnFields(ScriptFields&)` | variables shown in the editor inspector (`Float`, `Int`, `Bool`, `Vec3`, `Color`); values set in edit mode are saved with the scene and applied before `OnCreate` |

| Helpers (protected members of `Script`) | |
|-----------------------------------------|-|
| `Self()`, `GetScene()`, `Transform()` | the entity, its scene, its transform |
| `Get<T>()`, `TryGet<T>()`, `Has<T>()` | components of the entity |
| `Find(name)` | first entity with that name (invalid `Entity` if none) |
| `Spawn("cube", "Name", position)` | entity with a mesh (`cube`, `sphere`, `plane`) |
| `AttachScript(entity, "ClassName")`, `Destroy(entity)` | (destruction happens at the end of the frame) |
| `KeyHeld(Key::W)`, `KeyDown`, `KeyReleased` | keyboard (ignored while a UI text field has focus) |
| `MouseHeld(MouseButton::Right)`, `MouseDown`, `MousePosition()`, `MouseDelta()`, `Scroll()` | mouse (ignored over a UI) |
| `Time()` | scene time in seconds |
| `Log("x = {}", x)`, `LogWarning`, `LogError` | engine log, `std::format` syntax |

Any engine header (components, `Entity`, `Scene`, GLM) can be used. Exceptions thrown by a script are caught and reported, and that script pauses until the next reload.

## Rules of thumb

- **Reach the engine through `Script` / `Host()`.** Don't call `Input::...` or the log macros directly. The module is a separate binary and would read its own, empty copies of the engine's global state.
- **New component types** used by scripts should be declared in the game executable (or the engine), not only in the module. Component storage created by code inside the module would dangle after it is unloaded.
