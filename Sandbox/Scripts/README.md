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

### Variables in the editor

Public `float`, `int`, `bool`, `glm::vec3`, `Entity` and `std::string` members show in the inspector. Drag an entity from the hierarchy onto an `Entity` field, or a file from the content browser onto a text field. In edit mode their values are saved with the scene; in play mode you edit the running script. Use the macros for anything else:

```cpp
public:
    float Speed = 0.8f;                          // shown
    TNGINE_FIELD(Range(0, 5)) int Turns = 2;     // a slider (also Speed(x) and Color)
    TNGINE_HIDE() bool DebugDraw = false;        // not shown
private:
    TNGINE_FIELD() float m_Wobble = 0.2f;        // private, shown as "Wobble"
```

TNgineHeaderTool reads this folder before each build of the module (live-coding rebuilds too), so new variables show up as soon as the module reloads. Field values survive hot reloads on their own.

Attach it to an entity (from the game or from another script):

```cpp
entity.AddComponent<ScriptComponent>("Rotator");   // game code
AttachScript(entity, "Rotator");                    // inside a script
```

From the editor: **New C++ script...** (Add Component, or the script class picker) writes `<Name>.cpp` here from a template and attaches it; **Open** opens a script in your code editor.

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
| `PlaySound(path, volume)` / `PlaySoundAt(path, position, volume)` / `StopSound(id)` | sounds from `Audio://`, flat or in 3D |
| `LoadScene("Level2")` / `ReloadScene()` | another level (or this one from its start) at the end of the frame |
| `SetPaused(true)` / `IsPaused()` / `Quit()` | the game stands still (physics, animation, sounds, OnUpdate; OnGUI goes on: a menu can resume it), and ends (in the editor: play mode stops). `PauseMenu.cpp`: Escape / P / Back, with keyboard and gamepad navigation |
| `GetScript<T>(entity)` | another script of an entity by its type (this entity by default), nullptr if none |
| `OnGUI(UI::Context& ui)` | the game's interface (score, hints, menus) over the game view while playing, with the engine UI (`ui.Text`, `ui.Button`, boxes) |
| `OnCollisionEnter / OnCollisionExit(Entity other)` | a contact with another collider began / ended (after the physics step) |
| `OnTriggerEnter / OnTriggerExit(Entity other)` | an overlap with a trigger collider began / ended |
| `OnAnimationEvent(const std::string& name)` | an event of a clip played by this entity's animator, or a child's (a footstep) |
| `OnFields(ScriptFields&)` | extra inspector variables added by hand; public members and `TNGINE_FIELD` ones are found without it |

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
