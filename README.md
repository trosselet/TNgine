# TNgine

A cross-platform C++20 3D engine (Windows, Linux, macOS) built around a
graphics-API-agnostic **RHI** (Rendering Hardware Interface), with **live shader
hot reload**.

## Building

### Prerequisites

| Platform | Requirements |
|----------|--------------|
| All      | CMake ≥ 3.25, a C++20 compiler, the [Vulkan SDK](https://vulkan.lunarg.com/) (headers, `glslc`, validation layers) |
| Windows  | Visual Studio 2022 (MSVC 19.38+) |
| Linux    | GCC 12+ or Clang 15+, Ninja, `libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libwayland-dev libxkbcommon-dev wayland-protocols` |
| macOS    | Xcode 15+ command line tools, Ninja; Vulkan runs on Metal through MoltenVK (shipped with the SDK) |

GLFW, spdlog, EnTT, tinygltf and (if missing from the SDK) Vulkan Memory Allocator are fetched automatically by CMake.

### Commands

```bash
# Windows
cmake --preset windows-vs2022
cmake --build --preset windows-debug        # or windows-release

# Linux
cmake --preset linux-debug
cmake --build --preset linux-debug

# macOS
cmake --preset macos-debug
cmake --build --preset macos-debug
```

The executable is written to `build/<preset>/bin[/<Config>]/TNgine(.exe)`.
Opening the folder in Visual Studio, CLion or VS Code picks up `CMakePresets.json` directly.

### Options

| Option | Default | |
|--------|---------|-|
| `ENGINE_ENABLE_VULKAN` | ON | Vulkan backend |
| `ENGINE_ENABLE_D3D12` / `ENGINE_ENABLE_OPENGL` | OFF | Reserved for future backends (see `Backends/README.md`) |
| `ENGINE_ENABLE_HOT_RELOAD` | ON | Read `Content/` from the repository and hot reload shaders |
| `ENGINE_BUILD_SANDBOX` | ON | Example application |
| `ENGINE_BUILD_EDITOR` | ON | Standalone editor (`TNgineEditor`) |
| `ENGINE_ENABLE_LTO` | OFF | Link-time optimisation (Release) |
| `ENGINE_ENABLE_ASAN` | OFF | AddressSanitizer (MSVC, GCC, Clang) |
| `ENGINE_OPTIMIZE_DEBUG` | ON | Debug builds compile the engine's hot modules (`ENGINE_OPTIMIZED_DEBUG_MODULES`: Core, Platform, RHI, Vulkan, Render, Scene, UI, Audio, Assets) optimized, like Unreal's DebugGame: scenes run at full speed while the editor, the engine glue and game scripts stay fully debuggable. Those modules get `NDEBUG` (glm's and EnTT's per-access asserts go; `TNGINE_ASSERT` stays), and the whole Debug build uses `_ITERATOR_DEBUG_LEVEL=1` (bounds checks kept, iterator tracking off). The stress scene (400 bodies poured into a pit) runs at 60 FPS in a Debug editor with this on, 10 FPS with it off. |
| `ENGINE_WARNINGS_AS_ERRORS` | OFF | |
| `ENGINE_BUILD_TESTS` | ON when TNgine is the top-level project and `Tests/` exists | Unit tests (development only) |
| `ENGINE_TESTS_RUN_ON_BUILD` | ON | Run the tests after each build that touches them or the engine |

## Unit tests (development only)

`Tests/` holds the engine's unit tests ([doctest](https://github.com/doctest/doctest)): containers, file system, scene and hierarchy, serialization, undo history, picking, gizmo, shadow cascades, UI window resizing and layouts, lights and environment settings, mesh processing, image decoding and mipmaps, glTF import (text and binary, PBR materials) and asset loading on demand. They run without a GPU or a window.

* **Automatic.** After each build that changes a test or an engine library, the tests run, and a failing test fails the build with the failing check printed. Building the Sandbox builds and runs them first.
* **By hand:** `ctest --preset windows-debug` (one CTest entry per test case), or `bin/<Config>/TNgineTests` (`--help` for filters, for example `-ts=Scene`).
* **Adding tests:** drop a `.cpp` file in `Tests/` (it is picked up automatically). `Tests/TestHelpers.h` makes CPU-only meshes and temporary folders.
* **Stress tests** (`Tests/Stress`): the engine under load. 600 bodies poured into a pit, a 120-link chain, a 20-box tower, 5000 raycasts checked against a brute-force test, 20000 entities in 100-deep hierarchies (world matrices, save, load, destroy), 1000 prefab copies with overrides, 300 audio voices with effects, 60 particle emitters at full rate, a million profiler scopes. They check that nothing breaks, drifts or explodes, and print their timings. The quick run skips them; build the `TNgineStress` target (or `TNgineTests --no-skip -ts=Stress`) to run them (about 10 s in Release, 3 min in Debug). `Scenes://Stress.tscene` pours 400 bodies into a pit to watch in the game or the Profiler.
* **Developers only.** The tests are not built when a game pulls TNgine in with `add_subdirectory` / `FetchContent` or when `Tests/` is missing. They are never installed, and `Tests/` is left out of source archives (`git archive`, GitHub "Download ZIP") through `.gitattributes`. Turn them off with `-DENGINE_BUILD_TESTS=OFF`.

## Running the Sandbox

| Input | Action |
|-------|--------|
| edit any file in `Content/Assets/Shaders/` | shader recompiled in the background and swapped live |
| `F5` | reload every shader |
| `V` | toggle VSync |
| `F10` / `F11` | borderless / fullscreen (press again for windowed) |
| `Esc` | quit |

Command line: `--vulkan`, `--d3d12`, `--opengl`, `--novsync`, `--validation`, `--no-validation`, `--no-hot-reload`, `--quality=auto|low|medium|high`, `--render-scale=0.75`.

**Render quality.** `auto` (the default) picks from the graphics card: `low` for older Intel HD Graphics and software rendering, `medium` for other integrated cards, `high` for the rest.

| Quality | 3D size | Sun shadows | Left out |
|---------|---------|-------------|----------|
| `low` | 75%, sharpened to the window's size | 2 cascades of 1024 | soft shadows, ambient occlusion, scene reflections, TAA (FXAA instead) |
| `medium` | 100% | 3 cascades of 1024 | scene reflections |
| `high` | 100% | 4 cascades of 2048 | nothing |

The window's title shows the quality in use, with `(auto)` when the engine picked it. The interface is always drawn at the window's full size. When the engine cannot start (no driver, or a missing Vulkan feature), a message box gives the reason and the path of `TNgine.log`.

## Shader hot reload

1. On startup, shaders are compiled from source at runtime with `glslc` (results cached in `Cache/Shaders`, so unchanged shaders load instantly).
2. A background thread watches the content folders (`ReadDirectoryChangesW` / `inotify` / `FSEvents`).
3. On a change, every shader depending on the file is recompiled **on a worker thread**. This includes shaders that `#include` it, since dependencies come from `glslc -MD`.
4. When compilation succeeds, the new shader replaces the old one, and every `ReloadablePipeline` using it is rebuilt. The old GPU objects are destroyed only once no in-flight frame uses them.
5. When compilation fails, the error is logged and the previous version keeps rendering, so a typo never crashes the game.

In development builds the engine reads `Content/Assets` **directly from the repository**, so there is nothing to copy or rebuild. The copy next to the executable, plus the build-time `.spv` files, are the fallback for running elsewhere.

## Scenes (ECS) and C++ scripting

A `Scene` is a world of entities built on [EnTT](https://github.com/skypjack/entt). Entities are IDs; data lives in components; systems iterate over views.

```cpp
Scene scene;
Entity player = scene.CreateEntity("Player");                  // ID, Tag, Transform, Relationship
player.GetTransform().Position = { 0.0f, 0.5f, 0.0f };
player.AddComponent<MeshRendererComponent>().MeshAsset = MeshFactory::CreateCube(device);
player.AddComponent<ScriptComponent>("Player");                  // C++ script class

Entity sword = scene.CreateEntity("Sword", player);           // child: follows the player

for (auto [handle, transform, mesh] : scene.View<TransformComponent, MeshRendererComponent>().each()) { /* ... */ }
```

* **Components:**
  * every entity: `IDComponent` (UUID), `TagComponent`, `TransformComponent`, `RelationshipComponent` (parent/children)
  * optional: `CameraComponent`, `MeshRendererComponent`, `DirectionalLightComponent`, `ScriptComponent`
  * your own: any struct can be a component.
* **Hierarchy.** Children inherit their parent's world transform. Re-parenting keeps the world position; destroying a parent destroys its children (deferred to the end of the frame, so it is safe from scripts).
* **`SceneRenderer`** draws every mesh entity from the primary camera with directional lighting.
  * Per-frame data (camera, light) and per-object data (matrices, colour, texture) go into bindless storage buffers, and each draw pushes only three indices.
  * It renders to the back buffer or to any texture (an editor viewport).
  * Its shaders are `Shaders/Engine/mesh.*`, hot reloadable.
* **Primitives.** `MeshFactory`: cube, sphere, plane, cylinder, cone, capsule, a grass tuft and a pine. A `MeshLibrary` names meshes (`"cube"`) so scene files and scripts refer to them by name.

**Saving and loading scenes.** Scenes are stored as readable JSON (`.tscene`), easy to edit by hand and to diff:

```cpp
SceneSerializerContext context;
context.Meshes = &meshLibrary;                                   // resolves "mesh": "cube"

SceneSerializer::SaveToFile(scene, "Content/Assets/Scenes/Level1.tscene", context);
SceneSerializer::LoadFromFile(scene, path, context, &error);     // replaces the scene content
```

```json
{
  "format": "TNgine.Scene", "version": 1, "name": "Sandbox",
  "entities": [
    { "id": "3845381412832203514", "name": "Spinner",
      "components": {
        "Transform": { "position": [0.0, 1.2, 0.0], "rotation": [0.0, 0.0, 0.0], "scale": [1.4, 1.4, 1.4] },
        "MeshRenderer": { "color": [0.95, 0.55, 0.25, 1.0], "mesh": "cube" },
        "Script": { "class": "Rotator" } } },
    { "id": "771625...", "name": "Moon", "parent": "3845381412832203514", "components": { "...": {} } }
  ]
}
```

* Entities keep their UUID, and the hierarchy is stored through `parent` ids. Rotations are written in degrees.
* Built-in components are serialized out of the box. Register your own:
  ```cpp
  SceneSerializer::RegisterComponent<Health>("Health",
      [](const Health& h, SceneSerializer::Json& j) { j["value"] = h.Value; },
      [](Health& h, const SceneSerializer::Json& j, const SceneSerializerContext&) { h.Value = j.value("value", 100.0f); });
  ```
* Unknown components and missing meshes are skipped with a warning, comments are allowed, and saving goes through a temporary file, so a crash never leaves a half-written scene.
* Running scripts get `OnDestroy` before a load, and the loaded scripts start with `OnCreate`.
* `Scenes://` maps to `Content/Assets/Scenes`. `VirtualFileSystem::ResolveWritePath` gives the disk location to save a virtual file to.

**Play / Stop.** The same serializer gives an in-memory snapshot, which is all an edit/play cycle needs:

```cpp
auto snapshot = SceneSerializer::Save(scene, context);   // Play: remember the edited scene
scripts.Update(scene, dt);                                // ... simulate
SceneSerializer::Load(scene, snapshot, context);          // Stop: back to the edited scene (same UUIDs)
```

* While stopped or paused, `ScriptEngine::UpdateModule(scene)` keeps live coding working (watch, build, swap) without running any script.
* `EditorCamera` (`Engine/EditorCamera.h`) is a free orbit camera for edit mode (right mouse: orbit, middle mouse: pan, wheel: zoom), passed to `SceneRenderSettings::OverrideCamera`.
* `SceneSerializer::Duplicate(scene, entity, context)` deep-copies an entity and its children (every registered component, new UUIDs) under the same parent.
* `SceneHistory` gives undo / redo from snapshots: `Capture(Save(...))` once an edit is finished, then `Undo(state)` / `Redo(state)` and `Load(state)`. Every kind of edit is covered, custom components included, with no per-command code. `Scene::Clear()` restarts entity ids, so save -> load -> save is identical.

**Picking and debug lines.**

```cpp
Ray ray = ScreenPointToRay(mousePosition, windowSize, view, projection);
PickResult hit = PickEntity(scene, ray);                 // closest mesh (oriented bounding box test)

renderer.DrawGrid(center, 20.0f, 1.0f, { 0.85f, 0.88f, 0.95f, 0.35f });   // queued for the next Render()
renderer.DrawBox(world, mesh->GetBoundsMin(), mesh->GetBoundsMax(), orange);
renderer.DrawLine(a, b, color);
```

* `SetLinesOverlay(true)` sends the following lines to an overlay drawn without depth test (gizmos).
* `DrawEntityShape(scene, entity, color, aspect)` draws an entity by what it is: mesh outline (`MeshUtils::ComputeOutlineEdges`: borders and creases, no face diagonals), camera frustum, light symbol. `DrawMeshOutline`, `DrawCameraFrustum`, `DrawDirectionalLight` and `DrawCircle` are available on their own.
* Meshes keep their local bounds (`Mesh::GetBoundsMin / GetBoundsMax`).
* Debug lines are depth tested and alpha blended. They need no vertex buffer: the vertices sit in a bindless buffer read with `gl_VertexIndex` (`Shaders/Engine/lines.*`, hot reloadable).

**Transform gizmo.** `TransformGizmo` moves (world axes), rotates (rings) or scales (local axes) an entity with the mouse. Handles keep a constant size on screen, snapping is optional, and parented entities get local values back.

```cpp
bool used = gizmo.Update(scene, selected, mouseRay, cameraPosition, mouseHeld);   // true: the gizmo owns the click
gizmo.Draw(renderer, scene, selected, cameraPosition);
```

**Assets: textures and glTF models.** `AssetManager` (`Render/Assets`) owns the mesh and texture libraries and fills them from files:

```cpp
AssetManager assets(&device);                                    // nullptr: CPU only (tools, tests)
assets.GetMeshes().RegisterPrimitives(device);                   // "cube", "sphere", "plane", "cylinder", "cone", "capsule", "grass", "pine"
Ref<RHITexture> bricks = assets.LoadTexture("Textures://bricks.png");
Ref<Model> table = assets.LoadModel("Models://Table/table.gltf"); // .gltf or .glb
Entity root = InstantiateModel(scene, *table);                   // Scene/ModelInstance.h

SceneSerializerContext context{ &assets.GetMeshes(), &assets.GetTextures() };
```

* **Names, not pointers.** Assets are referred to by name in scene files: a texture by its path, a model mesh as `<model>#<mesh>.<primitive>`, an embedded image as `<model>#image<i>`. Asking a library for a name that is not loaded loads it, so a scene that uses a model loads the model by itself.
* **Textures.** PNG, JPEG, TGA, BMP, PSD, GIF and HDR, decoded by stb_image (`ImageLoader`). Colour textures are sRGB, and the full mip chain is generated on the CPU, averaged in linear light. Data maps (normal, metallic-roughness, occlusion) are loaded linear under the name `<path>?linear` (`AssetManager::LinearName`), so one file can be used both ways.
* **Compressed textures** (`Render/Texture/TextureCompression.h`): pictures of 128 pixels or more are turned into BC7 blocks on all cores, which the graphics card reads directly: a quarter of the memory. The result is compared with the original, and a picture that would visibly suffer (some normal maps) stays as it is. What was made is kept next to the executable (`Cache/Textures`), by the content of the file: the next start does not even decode it, and a changed file is made again.
* **glTF 2.0** (`GltfImporter`, tinygltf): node hierarchy and transforms, triangle meshes (positions, normals, UVs, any index type; missing normals are computed) and metallic-roughness materials: base colour, metallic and roughness, normal, occlusion and emissive (with `KHR_materials_emissive_strength`). Buffers and images are read through the VFS, so `Models://` paths work for them too. Skins, morph targets, animations, alpha modes and other material extensions are not imported yet.
* **Instances are plain entities.** One entity per node, with a `MeshRenderer` for its mesh (one child entity per primitive when a mesh has several materials). Edit, duplicate, save and undo them like any other entity.

**PBR materials.** `MeshRendererComponent` carries a metallic-roughness material (`MaterialParams`, `Render/Material/Material.h`), the glTF 2.0 model:

```cpp
auto& ball = entity.AddComponent<MeshRendererComponent>();
ball.MeshAsset = assets.GetMeshes().Get("sphere");
ball.Color = { 1.0f, 0.78f, 0.34f, 1.0f };   // sRGB
ball.Metallic = 1.0f;
ball.Roughness = 0.3f;
ball.NormalMap = assets.LoadTexture(AssetManager::LinearName("Textures://bricks_n.png"));
ball.Emissive = { 1.0f, 0.4f, 0.1f };         // glows without light
```

* **Shading** (`Shaders/Engine/mesh.frag`, hot reloadable): GGX specular with a height-correlated Smith term and Lambert diffuse for the directional light; image-based light from the sky (below) with an analytic split-sum fit (Karis) and multiple-scattering compensation, so rough metals keep their brightness.
* **Normal maps without tangents.** The tangent frame is rebuilt per pixel from screen-space derivatives, so meshes need no tangent attribute (glTF / OpenGL convention, +Y up).
* **Every map is optional.** A missing map leaves its factor alone. All parameters and map names are saved in scene files; older scenes load with the defaults.
* **Inspector.** Metallic, roughness and emissive sliders, and one texture picker per slot (base colour, normal, metal / rough, occlusion, emissive) that lists the loaded textures of the right kind or loads a file.

**Point and spot lights.** `PointLightComponent` (colour, intensity, range) shines from the entity's position; `SpotLightComponent` adds a cone along the entity's forward axis (inner / outer half angles, degrees in scene files). The lights in view are gathered each frame into a bindless storage buffer and shaded in the same pass as the sun, with the same PBR response. The falloff is inverse square, windowed to reach zero exactly at the range, so a light costs nothing beyond it. In the editor they get a symbol (bulb and range circle, cone), can be picked, added from the inspector (Sun / Point / Spot buttons) and edited there. With **Cast shadows** they cast shadows too: a spot light gets one shadow map along its cone, a point light six (a cube). The maps are tiles of an atlas (`SceneRenderSettings::LocalShadowResolution`, 512 per tile; 4x4, 8x8 when needed), and the lights in view nearest the camera get them first (64 at most: for example 6 point lights and 28 spots). A light keeps its maps from frame to frame (`Scene/ShadowAtlas.h`): they are drawn again only when the light, or an object it reaches, moves or changes, so still lamps cost nothing. Plants (Foliage) do not cast shadows from them. `Scenes://Lights.tscene` is a night scene with a shadowed lantern among pillars and two spot lights.

**Many lights** (`Scene/LightClusters.h`): the view is cut into a grid of 24 x 14 cells by 24 slices of depth, each listing the lights that reach it (spheres, and cones for the spots), and a pixel only shades those of its cell. The grid is made on the CPU every frame: 0.6 ms for 2000 lights in view. `Scenes://Night.tscene` is a small town with 579 lights, 39 of them with shadows: its scene pass went from 13.3 ms to about 1 ms on the GPU. What counts is how many lights overlap in one place, so keep their **Range** as short as it looks right.

**Shadows.** The first `DirectionalLightComponent` casts cascaded shadow maps (`CastShadows`, `ShadowDistance`, both in the inspector and the scene file):

* **Cascades** (`Scene/ShadowCascades.h`): the view, up to the shadow distance, is cut into 4 slices (mostly logarithmic), each with its own 2048² orthographic map in a 2x2 depth atlas, drawn in one depth-only pass. Each cascade is fitted to a bounding sphere of its slice and snapped to whole texels, so shadows do not shimmer when the camera moves or turns. `SceneRenderSettings` sets the cascade count and resolution, or turns shadows off.
* **Filtering:** 3x3 taps of hardware PCF (compare sampler, `SamplerDesc::CompareEnable`), slope-scaled depth bias (`RasterizerState::DepthBias*`) and a normal offset against acne, and a fade at the shadow distance.

**HDR, bloom and tone mapping.** The scene is lit into an RGBA16F target, so highlights and emissive surfaces can go far above 1. Then:

* **Bloom:** a soft-thresholded, firefly-filtered 13-tap downsample chain (half resolution down to ~8 pixels) and tent-filtered additive upsamples; bright pixels glow.
* **Ambient occlusion** (Environment > Ambient occlusion, on by default): creases, corners and the ground under objects get darker. At half resolution, each point is put back in the world from the depth, its normal taken from its neighbours; 12 points around it on screen (a spiral turned per pixel) that stand in front of its surface within the **radius** darken it. A 4 x 4 blur that stops at depth edges smooths it, and the tone mapping pass multiplies the lit scene by it (not the bloom or the sky). **Radius** (metres) and **intensity** are saved with the scene. About 0.05 ms on the GPU in the sandbox.
* **Tone mapping** (`Shaders/Engine/tonemap.frag`, hot reloadable): exposure, then *Neutral* (Khronos PBR Neutral, the default: colours stay as authored up to ~0.8 and only highlights roll off), *ACES* (filmic) or *None*.
* **Per scene:** `Scene::GetEnvironment()` holds exposure, tone mapper and bloom settings; they are saved in the scene file (`"environment"`) and edited in the Scene window (Environment toggle). Debug lines and gizmos are drawn after tone mapping, so their colours stay exact.
* **Anti-aliasing** (World > Exposure, saved with the scene: `SceneEnvironment::Smoothing`):
  * **Temporal** (the default, `taa.frag`): the camera looks a fraction of a pixel aside each frame (16 places), and the frames add up to a smooth picture: edges, fences, grass, textures and highlights stop shimmering. The picture so far is read where each surface was in the previous frame: from the depth for what stands still, and from a pass that draws again what moved (`velocity.vert`: entities, skinned meshes, morph targets) over its own depth. What does not match is clipped to the colours around the pixel (no trails). It also smooths the ambient occlusion. A little sharpening gives back what the averaging softens.
  * **FXAA** (`fxaa.frag`, after FXAA 3.11 quality): edge search along the luma gradient of the tone-mapped picture plus sub-pixel blending. Used by thumbnails too (`SceneRenderSettings::SingleFrame`).

**Prefabs.** An entity with its children, saved as a reusable `.tprefab` file (`Scene/Prefab.h`) and placed as many times as needed, each copy with new UUIDs. The format is the scene format; the root's position is left out (a prefab goes where it is placed), its rotation and scale are kept.

```cpp
PrefabLibrary prefabs(context);                                     // cached by path
prefabs.Save(scene, lampPost, "Prefabs://LampPost.tprefab");
Entity copy = prefabs.Instantiate(scene, "Prefabs://LampPost.tprefab", { 4, 0, 2 });

// In a script:
Entity crate = SpawnPrefab("Prefabs://Crate.tprefab", { x, 7.0f, z });
```

**Linked copies:** the root of every copy carries a `PrefabInstanceComponent` (the prefab's path, saved with the scene; `PrefabLibrary::FindInstances` lists them). In the editor a copy shows `[prefab]` in the hierarchy and a prefab header in the inspector (also on its children): **Apply** saves the copy as the prefab and rebuilds every other copy in the scene from the new version (same place, same name); **Revert** throws the copy's overrides away; **Select** shows the file in the content browser; **Unpack** keeps the entities and drops the link. Saving an entity as a prefab (drag to the content browser, menu) makes it a copy of it, like Unity.

**Overrides:** what a copy changed compared to its prefab is tracked like Unity's overrides (`Scene/PrefabOverrides.h`):
* a field of a component on any of its entities (found by their names from the root), or a whole component added on the copy;
* the inspector's prefab header shows how many there are, and the tooltip lists them ("Lamp: PointLight.range");
* when the prefab changes (Apply from another copy), each copy is rebuilt from it and gets its own overrides back, while every other field follows the prefab;
* where a copy stands is never an override.

`Prefabs://` maps to `Content/Assets/Prefabs`. In the editor, the Assets window's Prefabs tab saves the selection as a prefab and places prefabs in the scene.

**C++ scripting with live coding.** A `ScriptComponent` names a `TNgine::Script` subclass. Scripts are compiled into a separate shared library that the engine loads at runtime:

```cpp
// Sandbox/Scripts/Rotator.cpp
class Rotator : public Script
{
public:
    float Speed = 0.8f;
    void OnUpdate(float dt) override { Transform().Rotation.y += Speed * dt; }
};
TNGINE_SCRIPT(Rotator)
```

```cmake
# CMake: build Sandbox/Scripts as a hot-reloadable module of the Sandbox executable
tngine_add_script_module(SandboxScripts HOST Sandbox SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Scripts")
```

```cpp
ScriptEngine scripts;                    // declare before the Scene it runs
scripts.LoadModule(desc);                // module name, folder, sources, rebuild command
scripts.Update(scene, dt);               // every frame
```

* **Live coding.** Save a script `.cpp` while the game runs:
  * the module is rebuilt in the background (about 3 s here) and swapped in about 20 ms, without restarting;
  * compiler errors are shown in the UI and the previous code keeps running;
  * builds launched from the IDE are detected too, and each loaded module gets its own PDB copy, so it works while debugging (any generator; with MSVC + Ninja the compiler environment is captured at configure time).
* **State.** Components survive a reload. A script's member variables survive through `OnSaveState` / `OnHotReload`.
* **Several scripts per entity**, like several MonoBehaviours on a GameObject:
  * In the editor, Add Component → Script: X adds a script next to the ones the entity already runs. Each script gets its own inspector section (class picker, fields, Remove), and the hierarchy lists them all ("Ball • Roller, ImpactSound").
  * Each script has its own instance, fields, collision callbacks, OnGUI and hot-reload state.
  * Scripts find each other by type, like `GetComponent<T>()`: `GetScript<Player>(other)` returns that entity's Player script, or nullptr if it has none (this entity by default).
  * In code, `ScriptComponent` holds the first script in `ClassName` / `Values` and the others in `Extra` (`Count`, `ClassAt`, `ValuesAt`, `Add`, `RemoveAt`), and `AttachScript` adds one. They are saved as `"more": [{ "class", "fields" }]`.
* **Inspector fields.** A script's public variables show in the editor's inspector, as in Unity. A macro shows private ones, as with Unreal's `UPROPERTY`:

  ```cpp
  class Player : public Script
  {
  public:
      float Speed = 4.0f;                               // public: shown
      TNGINE_FIELD(Range(0, 20)) float JumpSpeed = 6.5f; // options: a slider here
      TNGINE_HIDE() bool DebugDraw = false;              // public, not shown
  private:
      TNGINE_FIELD() float m_Health = 100.0f;            // private, shown as "Health"
      float m_Timer = 0.0f;                              // private, not shown
  };
  ```

  * Supported types are `float`, `int`, `bool`, `glm::vec3`, `Entity` and `std::string`. A file dragged from the content browser onto a text field writes its path there (`std::string JumpSound = "Audio://jump.wav";`). A `glm::vec3` gets a colour picker with `TNGINE_FIELD(Color)`, or when its name ends in `Color`. The other options are `Range(min, max)` and `Speed(drag speed)`.
  * **Entity references**, like Unity's object fields. An `Entity Follow;` member gets a slot in the inspector: drag an entity from the hierarchy onto it, click it to select that entity, or clear it with x. It is saved by UUID (`"Follow": { "entity": "<uuid>" }`) and resolved when the script starts. In copies (duplicate, paste, prefab), a reference to an entity inside the copy points at the copied entity; references to anything else are kept. The Sandbox's OrbitCamera has a `Follow` field, set to the Player in the default scene.
  * C++ has no reflection, so **TNgineHeaderTool** (`Tools/ScriptHeaderTool`) reads the module's sources before each build. That includes live-coding rebuilds, so a variable added while the editor runs shows up as soon as the module reloads. It writes one macro per script into a header that is force-included in the module; `TNGINE_SCRIPT` uses it. `OnFields` can still add fields by hand.
  * In edit mode, a value you change is saved with the scene (`"fields"` in the Script component). Every new instance gets it before `OnCreate`. A bullet marks the values set on the entity, and **Reset to defaults** goes back to the script's own values.
  * In play mode, the inspector edits the running instance directly; those changes end when the game stops.
  * Hot reload keeps every field's value, with no `OnSaveState` code. A value changed in play mode survives a recompile, even if the default in the source changed.
* **Levels.** `LoadScene("Level2")` replaces the running scene at the end of the frame (`Scenes://Level2.tscene`), and `ReloadScene()` restarts the current one. Every script of the old scene gets `OnDestroy`, and its sounds and contacts end. In the editor this happens in play mode, and Stop returns to the scene being edited. The Roller restarts the level with R, or when it falls off the world.
* **Game interface.** `OnGUI(UI::Context& ui)` draws the game's own HUD (score, health, hints, menus) with the engine UI. It is drawn over the game view while playing (viewport, maximized or Game window), below the view's tabs, one script after the other. The Sandbox's Roller shows its speed and controls, and TriggerZone its count.
* **Safety.** Exceptions thrown by a script are caught: only that script pauses.
* **Engine access.** Scripts reach the engine through the `Script` helpers and `IScriptHost` (input, log, time, meshes), never through the engine's statics (a module is a separate binary). The guide is in [`Sandbox/Scripts/README.md`](Sandbox/Scripts/README.md).

## Input: actions, axes, gamepads

Scripts read controls by name, so the same game plays with the keyboard, the mouse or a gamepad (`Engine/InputActions.h`):

```cpp
glm::vec3 move(Axis("Horizontal"), 0.0f, -Axis("Vertical"));   // W A S D / arrows / left stick
if (ActionDown("Jump")) Jump();                                 // Space / A (Cross)
```

* **Defaults:** axes Horizontal, Vertical, LookX and LookY; actions Jump, Fire and Restart. They are saved in `Assets://Input.json`.
* **Input window** (toolbar → Input):
  * the gamepads plugged in;
  * every action or axis, with its bindings and its live value (try the controls while it is open);
  * **+ Add** captures the next key, mouse button, gamepad button or stick push, and axes have **+ Negative** and a sign button;
  * every change is saved.
* **Gamepads** (up to 4) are read through GLFW's mappings: Xbox pads (XInput), DualShock 4, DualSense and DualSense Edge, Switch Pro and many more.
  * Their type (Xbox, PlayStation, Nintendo) is found from the vendor id, then from the name. The console logs every connection.
  * Button names follow the pad in hand: Cross / Circle / Square / Triangle, L1 / R1 and Options on PlayStation.
  * Sticks have a dead zone, and triggers read 0..1.
  * Dropping SDL's community `gamecontrollerdb.txt` into `Assets/` adds hundreds of other controllers. An unknown controller is reported once.
* **Keys** are physical positions, but they are shown with the letter printed on them: the W position reads Z on an AZERTY keyboard.
* The Roller (Physics demo) uses these controls: left stick to roll, A / Cross to jump, Start to restart.

## Physics

TNgine has its own rigid body physics (`Scene/Physics.h`, no external library), driven by components:

| Component | What it does |
|-----------|--------------|
| `RigidbodyComponent` | **Dynamic**: falls, gets pushed, tips over and spins. **Kinematic**: moved by its `Velocity` / `AngularVelocity` (scripts), pushes dynamic bodies, is never pushed. **Static**: never moves. It also has mass, gravity scale, bounciness (0 by default, like Unity), friction, damping, **Freeze rotation** (characters stay upright), **Continuous** (every body that moves further than its own thickness in a step is swept along it, so it neither sinks into floors nor passes through thin walls, and keeps its momentum for what it hits; this one starts at half the thickness; the ray goes from the centre, so a body grazing an edge can still clip it) and a starting velocity and spin. |
| `BoxColliderComponent` | An oriented box (the entity's rotation and scale apply), with size and offset. |
| `SphereColliderComponent` | A sphere, with radius and offset. |
| `JointComponent` | Ties this body to another one, or to a point of the world. **Ball** keeps the anchors together (pendulums, chains); **Hinge** also lets it turn only around an axis, with optional angle limits and a motor (doors, wheels, windmills; scripts read its `Angle`); **Slider** keeps it from turning and lets it move only along an axis, with distance limits and a motor (lifts, drawers, pistons; scripts read its `Position`); **Rope** never lets them get further apart than a length; **Spring** pulls them back to a length (stiffness, damping). **Auto configure** takes the length or the other anchor from where things are placed. |
| `CapsuleColliderComponent` | A capsule along the entity's Y axis, with radius, end-to-end height and offset: characters (with Freeze rotation) and rolling logs. |
| `MeshColliderComponent` | The entity's own mesh, triangle by triangle: levels, buildings, furniture. For what does not fall (no Rigidbody, Static or Kinematic). A Dynamic body with it uses its **convex hull** (as **Convex** does for the others): the smallest solid without hollows around the mesh, at most 64 corners (`Scene/ConvexHull.h`), made once and kept with the mesh. Hulls collide with boxes and other hulls by their faces and edges (resting faces keep up to 4 points: they stand and stack), with balls and capsules by their nearest point, and by their corners with meshes and terrains; their inertia is their solid's (a cylinder rolls, a cone stands on its base). The Physics demo has two barrels rolling down the ramp and two cones. Solid from the front of its triangles, or from both sides with **Double sided** (open meshes). Added to a model's root, it goes to all its parts. The triangles sit in a tree made on first use (about 85 ms for 130,000); edges inside a flat floor are known, so nothing catches on them, and one mesh can push several ways at once (a floor and a wall). |
| `CharacterControllerComponent` | A character moved by scripts, like Unity's Character Controller: `Move(velocity * dt)` (`Physics::MoveCharacter`). The upright capsule slides along walls, walks up slopes up to **Slope limit**, steps over edges up to **Step offset** (a short ray checks it is a step, not a steep slope), keeps to the ground going down slopes and stairs, and pushes dynamic bodies (**Push strength**). `Grounded`, `HitSide`, `HitCeiling` and `GroundNormal` tell what happened; gravity and jumps are the script's. Bodies and raycasts see its capsule. The `CharacterMover` sample script walks it relative to the camera and jumps, and `Scenes://Character.tscene` has ramps, stairs, a ledge and crates. |

A collider without a rigidbody is a static obstacle (ground, walls, ramps). **Is trigger** makes a collider report overlaps without blocking anything.

**Contacts:** box faces resting on each other keep all four corners (corners up to 2 cm apart count as speculative contacts), friction acts at the centre of each contact with a twist part, impulses are fully warm-started from the last step, and balls and capsules have a little rolling resistance so they come to a stop. A tower of 20 boxes stands still.

**Sleeping:** a dynamic body at rest for a second falls asleep (`PhysicsWorld::AllowSleep`, `SleepDelay`). It then gets no gravity and no solving, and is not tested against static things or other sleeping bodies, so a big pile of resting crates costs almost nothing. Its contacts carry on (no End events). It wakes when something moving (faster than `WakeSpeed`, 0.25 m/s) touches it, when its support moves away or disappears, when a script sets its velocity or adds a force, when it is moved by hand, or when a joint ties it to a moving body or its motor turns. In play mode the inspector shows Awake or Sleeping (with a **Wake** button), and the Profiler counts the sleeping bodies.

**Speed:** the contact solver works on packed copies of the bodies' velocities with each contact's lever arms and inverse-inertia turns computed once per step, and stops before `Iterations` (40) once no impulse changes any more (steps with joints always get every pass). Per-step maps are flat hash maps (`Scene/FlatMap.h`) kept from step to step, so a step allocates next to nothing. `PhysicsWorld::MaxStepTime` (12 ms) caps the real time one frame's steps may take: a frame that cannot catch up drops the rest instead of spiralling (each frame slower than the last). 600 awake bodies: 16 ms per step before these changes, 6.4 ms now.

**Broad phase (spatial partitioning):** every collider is a leaf of a dynamic bounding volume tree (`Scene/AabbTree.h`, a binary tree of boxes like Box2D's and Bullet's) kept from step to step. Each leaf holds a slightly enlarged box, stretched the way the body moves, so a body that moves a little costs nothing; one that leaves its box is taken out and put back where it adds the least surface, and rotations keep the tree balanced. Each awake body asks the tree which shapes its box overlaps (about log n nodes visited instead of every shape); static and sleeping things only meet what moves. Only those pairs go to the exact tests. 1200 pegs in a wall with 300 balls falling through (every shape in the same slice along X, the worst case for the old sort along one axis) went from 12.7 to 1.0 ms per step, and a settled pile of 600 sleeping bodies from 1.45 to 0.9 ms. The Profiler shows the tree (shapes, depth, pairs, nodes visited). Queries use a second tree of every collider kept in the scene (`Physics::ColliderIndex`, made on first use): `Physics::Raycast` (and so scripts' raycasts, projectiles, spring arms and continuous collision) and `MoveCharacter` visit only the colliders near the ray or the path. 5000 raycasts over 1000 boxes went from 66 to 0.6 microseconds each, with the same hits as testing every box. A collider added, removed or destroyed is seen by the next query (component signals); moves are picked up at the engine's sync points (before and after the physics step, after the scripts, after the navigation agents), and a character right after its move. Like Unity's physics queries, a collider a script teleports far away is seen there from the next sync on: call `Physics::SyncColliders(scene)` to see it at once. Small moves between syncs are still found, since each leaf is a little larger than its collider and stretched the way it moves.

```cpp
Physics::PhysicsWorld physics;                    // the editor owns one (EditorLayer::GetPhysics)
physics.Step(scene, dt);                          // fixed 60 Hz steps, Begin / End events
for (const auto& e : physics.GetEvents()) { ... } // contacts and trigger overlaps
Physics::RaycastHit hit;
Physics::Raycast(scene, origin, direction, 50.0f, hit);   // the closest collider
```

* **How it works:**
  * a sweep-and-prune broad phase, then exact contacts:
    * box / box: separating axes, up to 4 points from face clipping, so a box rests on a whole face;
    * box / sphere and sphere / sphere;
    * capsules against everything: closest points between segments, and both round ends against boxes, so a lying capsule rests on its length.
  * rigid body rotation: inertia from the collider, angular velocity, contact torques, so boxes tip over edges and tumble and balls roll without sliding;
  * sequential impulses with friction and one bounce per contact, kept from step to step (warm starting), then a position correction;
  * bodies that stay almost still for half a second rest, so their leftover speeds are dropped and stacks do not creep. A hit, a lost support or a script wakes them at once.
  * Tests check that a 6-crate tower stands for 5 s, a crate past a ledge tips over, a tilted crate settles flat, and a ball rolling down a slope spins as fast as it moves.
* **Scripts** get `OnCollisionEnter / Exit(Entity other)` and `OnTriggerEnter / Exit(Entity other)` after each physics step, before `OnUpdate`. Helpers: `Raycast(origin, direction, distance, hit)` (skips the entity itself), `AddForce(newtons)` and `AddImpulse(velocity change)`.
* **Editor:**
  * Add Component offers Rigidbody, Box Collider and Sphere Collider, sized to the entity's mesh. A plane gets a solid slab under it, and a rigidbody brings a collider with it.
  * The inspector has their sections (also for multi-selection), plus Fit to mesh.
  * The selection's colliders are drawn in green (triggers in blue); Settings has **Show all colliders**.
  * The physics runs while playing, and Stop puts everything back.
* **Demo:** open `Scenes://Physics.tscene` (content browser, Scenes) and press Play.
  * Roll the blue ball with W A S D and jump with Space (the `Roller` script, with a ground check by ray cast). The camera follows it through its `Follow` field.
  * A wrecking ball on a rope (a Joint) swings through the crate towers at the start. Watch the bouncy balls, the logs (capsules) rolling down the ramp and the kinematic `Pusher` (`Mover` script). Roll into the swing door (a Hinge with limits); the windmill turns on a motorized Hinge; the lift rides a Slider driven by the `Piston` script.
  * The green `Paint zone` trigger paints what enters it (`TriggerZone` script, logged in the console).

## Movement components (Unreal-style)

Ready-made behaviours, like Unreal's movement and trail components, with nothing to script (`Scene/Movement.h`). They run after the scripts each frame, and the spring arms run last.

* **`TrailComponent`:** a fading ribbon behind a moving entity (sword swings, rockets, magic), like Unreal's ribbon trails and Unity's Trail Renderer. A point is dropped every **Min distance**, and each lasts **Lifetime**. Width and colour fade from head to tail, it can glow (**Intensity**) and is additive or alpha blended. It is drawn as camera-facing triangles from a bindless buffer, soft at its edges, in one draw call for all trails.
* **`RotatingMovementComponent`:** spins at a **Rate** per axis (degrees per second), around its own axes or the world's (coins, fans, planets).
* **`ProjectileMovementComponent`:** flies from its forward axis at **Initial speed** when the game starts (scripts: `Launch(velocity)`), with gravity and a speed limit. A ray along its path finds what it hits: it **bounces** off (bounciness, friction, coming to rest) or sticks in. **Rotation follows velocity** turns arrows nose first, and **Lifetime** destroys it after a time. The editor draws its arc.
* **`SpringArmComponent`:** a camera boom. Its children (a camera) are held **Arm length** behind it, looking along it, from a **Target offset** with a **Socket offset**. Walls between pull them in at once (a ray, keeping **Probe size** away), and the length grows back with **Lag**. The editor draws the arm.
* **`SplineComponent`** (`Scene/Spline.h`): a smooth curve through points (Catmull-Rom: it passes through each one), open or a closed loop, in the entity's space. The inspector edits, adds and removes the points, and the view draws every curve (its points when selected). `Spline::Evaluate`, `Tangent`, `Length` and `ParameterAtDistance` are there for scripts.
* **`SplineFollowerComponent`:** travels along a spline (dropped on its slot) at a **Speed**, in a **Loop**, **Ping-pong** or **Once**, from a **Start distance**, facing along the curve if asked: rails, wagons, platforms, patrols.
* **`RadialForceComponent`:** pushes the dynamic rigidbodies around it out (or in). A blast (`FireImpulse()`, **Fire on start** or every **Repeat** seconds) gives a speed, with an **Upward bias** and the same for every mass if asked. A steady **Force** acts every step (negative: a pull, like a vortex). Both are linear or constant over the **Radius**, which the view draws.
* **`TextRenderComponent`:** text in the world (signs, labels, scores, damage numbers), like Unreal's Text Render. It uses the interface's SDF font, so it is sharp at any distance. The **Text** can span several lines (typed `
` in the inspector), with a line **Size** in metres, a colour, an **Intensity** above 1 that glows, left / centre / right alignment, and it can **face the camera**. It is unlit and drawn after the solid objects in one call. Scripts change it at any time: `Get<TextRenderComponent>().Text = "Score: 10";`. The renderer gets the font through `SceneRenderer::SetTextFont`, so the scene module needs no UI.
* **`BillboardComponent`:** turns the entity's drawing to face the camera (upright, or fully), with a rotation offset: signs, sprites, far trees. Only the drawing turns; its transform and colliders stay.
* `Scenes://Movement.tscene` has orbiting spheres with trails, spinning coins, bouncing balls and arrows that stick into a wall (thrown again by the `Relauncher` sample script), wagons on a closed track and a lift on a curve, a bomb that blasts a crate pile every 4 s, signs that face the camera, a glowing title and labels (Text Render), and a camera on a turning spring arm that keeps in front of the pillars.

**Terrain** (Add Component > Terrain, `TerrainComponent`, `Scene/Terrain.h`): a landscape from a square grid of heights centred on the entity, drawn by its Mesh Renderer (the material; textures repeat every **Texture tiling** metres) and solid for bodies, characters, raycasts and navigation. **Size**, **Height** (metres at the top value) and **Resolution** (33 to 513 points per side; changing it resamples the shape) are set in the inspector. Sculpt in the scene view with **Raise**, **Lower**, **Smooth** and **Flatten** (pulls towards the height where the stroke starts): pick a tool on the selected terrain, paint with the left mouse (Shift: the other way, Esc: stop), set the brush's radius and strength; each stroke is one undo step. The mesh is rebuilt when the heights change; every cell is cut along the same diagonal in the mesh, the collisions and `Terrain::Sample`, so they agree. Physics sees the terrain as a shape of its own (`Shape::Kind::Terrain`): spheres and capsules touch it along their surface, boxes by their corners and edge middles; raycasts march through it and refine the hit. Heights are saved as 16-bit values in base64 (under a millimetre off). **Layers** (up to 4) are painted over the base material: click one and paint (Shift: erase): each has a colour, a roughness and an optional texture with its tiling. **Paint slopes over** puts a layer everywhere steeper than an angle (rock on cliffs). The weights are kept per point and sent to the GPU as one RGBA8 map (only the rows painted); noise in the shader makes the borders ragged and varies the ground. `Terrain::LayerAt` tells scripts what is underfoot. Scripts can sculpt with `Terrain::Sculpt` and read the ground with `Terrain::Sample`. `Scenes://Terrain.tscene` has rolling hills with a valley, balls rolling down into it and crates on the slopes, rock on the steep parts, a dirt path, snow on top, grass, pines and boulders, and a lake with a beach and floating crates.

**Foliage** (Add Component > Foliage on a terrain, `FoliageComponent`, `Scene/Foliage.h`): grass, trees, rocks spread by the thousand. Each type is any mesh with a colour (and a cut-out texture), a density per 100 square metres, a range of sizes, the steepest ground it accepts and what it grows on (anywhere, the unpainted ground or one painted layer, thinner towards the edge of the paint). Where they stand follows from those settings, so nothing is stored and painting or sculpting moves them along. They bend in the wind (**Sway**), shrink away near their **View distance** and may cast shadows from the sun. The instances live in one GPU buffer per type, built when something changes, and are drawn by 12 m tiles in view: no CPU cost per plant. **Solid** types (tree trunks, boulders) stop bodies, characters, raycasts and navigation: upright capsules in a grid that physics sees as one shape. Presets add grass, pines and rocks (built-in meshes `grass` and `pine`).

**Water** (Create > Water, `WaterComponent`, `Scene/Water.h`): a level rectangle of waves around the entity. The shader reads the scene's depth: the bottom shows through near the shore and fades into the deep colour (**Clarity**), foam lines the shore and whatever stands in the water, the sky and the sun reflect on it, and a camera under the surface sees through coloured water. Dynamic bodies float on the very waves that are drawn (`Water::Wave` and `water.glsl` are the same formula): each part of a body under the surface is pushed up against gravity, in times its weight (**Buoyancy** 1.7: about 60% under, whatever the mass), so planks lie flat and crates bob, and is slowed by **Drag**. `RigidbodyComponent::Buoyancy` scales it per body (0 sinks). Scripts ask `Water::DepthAt(scene, point)`. The reflections are the sky's only, not the scene's.

## Navigation

Agents find their way round the level, like Unity's NavMesh and NavMeshAgent, on a grid (`Scene/Navigation.h`):

* **Bake:** when the game starts (if the scene has Nav Agents), a grid over the static colliders records, per cell, the topmost surface and whether an agent fits there. A cell must be gentle enough (**Slope limit**) and give room for the agent's radius and height, so walls are kept at a distance. Neighbouring cells connect when the height between them is a step. The agent's size comes from its Character Controller. Shapes are bucketed by area: a 60 x 60 m level with 150 blocks (22 500 cells) bakes in about 14 ms (Release).
* **Paths:** A* over the 8 neighbours (no cutting corners), smoothed into straight runs, from and to the nearest walkable cells. `Navigation::FindPath` is false when nothing joins them.
* **`NavAgentComponent`:** **Speed**, **Stopping distance**, **Turn speed** and **Follow** (an entity it goes after, re-planned when the entity moves away). Scripts call `Get<NavAgentComponent>().SetDestination(point)`, `SetFollow(id)` or `Stop()`, and read `Arrived` and `PathFailed`. With a Character Controller it walks through it (gravity, bodies and walls included), else it glides along the surface, turning to face where it goes. Agents move after the scripts each frame.
* **Editor:** Settings > **Show navigation** draws the walkable cells (re-baked every couple of seconds in edit mode) and, while playing, the agents' paths. The inspector has a Nav Agent section with a Follow slot (drop an entity) and the agent's state.
* `Scenes://Character.tscene` has three chasers that go after the hero round ramps, stairs and crates. Only the topmost surface of each cell is kept (no walking under bridges yet).

## Animation

`AnimationComponent` animates an entity's transform with keyframes (`Scene/Animation.h`): doors, lifts, platforms, spinning signs.

* **Keys:** each one holds a time, position, rotation and scale (local to the parent). In between, positions and scales are blended and rotations take the shortest arc, at constant speed or eased in and out (**Smooth**).
* **Playback:** **Once** (stops on the last key), **Loop** or **Ping-pong**, at any speed. It plays on start or when a script calls `Get<AnimationComponent>().Play()` / `Stop()`. Animations run before the physics and the scripts each frame.
* **Editor (inspector):**
  * Scrub the **Time** slider to preview. Place, turn or scale the entity, then **Key** records it at that time and moves the slider on by one second.
  * Each key can be jumped to, retimed or removed, and the play mode and speed are set here.
  * A selected animation shows its path, with dots at the keys.
* **Saved** with the scene (rotations in degrees). The demo's Beacon flies over the paint zone and back.

**Imported animations and skinning** (glTF, `Scene/ModelAnimator.h`), like Unity's Animator and Skinned Mesh Renderer:

* **Clips:** a model's animations (translation, rotation and scale channels, linear, step or cubic curves) are imported with it. A model with clips or a skin gets an `AnimatorComponent` on its root: the clip to play, Play on start, Loop and Speed (negative plays backwards). Scripts call `Get<AnimatorComponent>().Play("Run")` (at once), `CrossFade("Run")` (blended from the current pose over the animator's **Cross-fade** time, or `CrossFade("Run", 0.4f)`) or `Stop()`. During a cross-fade both clips play and each animated property is blended (rotations by slerp); a property only one clip animates keeps that clip's value. In play mode the inspector picks the clip from the model's list (with a cross-fade), plays or stops it and shows the time.
* **Blend trees:** a named mix of clips that follows a parameter the game sets: idle at 0, walk at 1.5, run at 4, and `SetFloat("Speed", speed)`. With a second parameter the clips sit in a plane (walking forward, back and sideways). Their cycles are kept in step whatever their lengths, so feet do not slide between a walk and a run. A blend tree is played by its name, like a clip (`CrossFade("Locomotion")`).
* **State machine:** **Make a state machine...** in the Animator's inspector opens its graph (`Editor/EditorAnimator.cpp`). A state plays a clip or a blend tree; transitions lead from one to the next over a cross-fade, when all their conditions hold (`SetFloat`, `SetBool`, `SetTrigger`: a trigger stays until a transition uses it up) and, if asked, at a point of the motion (0.9: near its end). Those from **Any state** are looked at first (hit, fall, die). Right-click a state for a transition, then click where it leads; drag states to move them, the background to look around. While playing, the state it is in lights up and parameters can be tried from the window. Scripts read it with `IsIn("Jump")` and force it with `GoTo("Jump")`; `Play` and `CrossFade` with a clip take over from it. A fade cut short by another goes on from the pose it had reached.
* **Layers:** other motions over the main one, in order, each with a weight, on the whole body or **from a bone** on: `PlayLayer("Arm")` waves while the legs keep walking, `StopLayer("Arm")` fades it out, and a layer that does not loop ends by itself. **Additive** layers add what their clip changes since its first frame (breathing, leaning, recoil). Where nothing else is animated they go over the model's rest pose. A layer given another motion starts it at once: to blend two, use two layers.
* **Events:** something at a point of a clip (a footstep, the hit of a sword), added in the Animator's inspector. The scripts of the animator's entity and of its parents hear it: `void OnAnimationEvent(const std::string& name) override`. In a blend tree only the clip with the largest share speaks.
* **Root motion:** for clips that travel. What the clip moves its root bone by, along the ground, is taken from the bone and given to the entity, through its Character Controller if it has one (walls stop it) and across loops and cross-fades. `RootDelta` says how far it went. **Turns too**: the clip's turns around the up axis turn the entity as well (a turn on the spot, a curved walk; `RootTurn`); off, they stay on the bone (a walk's sway).
* **Inverse kinematics** (`Scene/ModelIK.cpp`): bones adjusted to the world after the animation, at the end of the frame:
  * **Foot on the ground:** a ray finds the ground under each foot; the foot goes there and takes its slope, the hips come down for the lowest one and the knees bend. Stairs and slopes look right with clips made for flat ground.
  * **Hand to a target:** the hand reaches an entity (a door handle, a wheel), the arm bends. **Look at a target:** the head turns to an entity, up to an angle, and lets go of what is behind.
  * Each has a weight, and a target can come and go (eased): `Get<AnimatorComponent>().FindIK("Head")->Target = entity.GetUUID()`.
* **Morph targets** (`MorphTargetsComponent`): the shapes of a face or any mesh (smile, blink), as many as the model has, by name in the inspector. Clips animate their weights and scripts can set them. The GPU adds only those in use, shadows included.
* **Skinning:** a skinned mesh (`SkinnedMeshComponent`) follows up to 8 joints per vertex (4 cost less: the importer keeps 4 when no vertex needs more). The joints are the model's bone entities: animate them, or move them by hand, and the mesh bends. The joints and weights live in a per-mesh GPU buffer that the vertex shaders read by vertex index, so other meshes keep their format. Each frame's joint matrices go in one buffer, and shadows bend too.
* Animators and skins point at their bones by UUID. Copies and prefabs point at their own bones, and the clips come back from the model file when the scene loads.
* `Models://Puppet/puppet.gltf` is a generated character (7 clips, 4 face shapes) and `Scenes://Puppets.tscene` shows three: one going from standing to running and back and jumping (a state machine driven by the `PuppetShow` sample script), one waving while walking on a slope (its feet follow it), one talking and nodding. All look at the ball that goes around, and the steps of the first are heard (events).
* `Models://Tentacle/tentacle.gltf` is a generated sample: a tentacle skinned to 4 bones, with **Wave** and **Curl** clips and a spinning cube. `Scenes://Animation.tscene` plays three copies: a wave, a slow wave, and one going from clip to clip with cross-fades (the `ClipCycler` sample script).

## Sky, fog and colour grading

The scene's environment (saved with it, edited in the hierarchy panel's **Environment** section) has a procedural sky and distance fog:

* **Sky:** a gradient from the ground colour through the horizon to the top, drawn behind everything in the HDR pass. A sun disc with a soft halo sits where the directional light comes from; its size and intensity can be set, and above 1 it glows through the bloom. With the sky off, the clear colour shows.
* **Fog:** far surfaces fade into the fog colour, exponentially from a start distance. The horizon of the sky thickens with it so they meet, and **Fog = horizon** matches the colours.
* **Light from the sky** (`Scene/SkyLighting.h`): every surface is lit by the whole sky and reflects it, blurred by how rough it is. The gradient is the same all around the vertical axis, so a small table (64 elevations x 8 roughness levels, plus a row of diffuse light) holds it all; it is made again on the CPU when a colour changes. The directional light's **Ambient** scales the diffuse part, **Reflections** the other; an Ambient under 0.2 dims the reflections too, for nights and interiors. A dark sky lights less.
* **Reflection probes** (Add > Reflection Probe, `ReflectionProbeComponent`, `Scene/ReflectionProbes.h`), like Unity's baked ones: what is around a point, for what the picture does not show (behind the camera, off screen). **Bake** (in its inspector, or Entity > Bake reflection probes for all of them) renders the scene six times from it, at its Resolution, in HDR; the six faces become a panorama, saved as `Textures://Probes/<scene>_<id>.hdr` and blurred by roughness like a sky image. Surfaces inside its box reflect it instead of the sky: the reflected ray is followed to the box's walls (box projection), so a room's walls are where they are, not around the probe. It fades over its Blend distance at the box's sides; overlapping probes share by their order. The renderer reads them back when the scene loads, the game too. A probe in the Materials scene shows the spheres reflecting the floor and each other.
* **Reflections of the scene** (`reflections.glsl`, World > Bloom, occlusion, reflections; `SceneEnvironment::SceneReflections`): smooth surfaces and water also reflect what is around them. While a surface is shaded, a ray follows its reflection across the previous frame's picture, against its depth: each has its own normal map and roughness, and the surfaces rougher than 0.5 cost nothing. Rough ones scatter the ray, another way each frame (the temporal anti-aliasing smooths it). What the picture does not show (off screen, hidden, behind the camera) is left to the sky, with a soft border. Perspective views only.
* **Sky image:** drop a panorama (equirectangular, 2:1, `.hdr` best) on the slot under **Sky** to replace the gradient, and turn it with **Sky rotation**. It is blurred once when loaded (GGX, 7 mip levels, all CPU cores; 66 ms for the 1024 x 512 sample) and its diffuse light kept as spherical harmonics. Its sun does not cast shadows: turn the directional light to match. Reflections show the sky only, not the other objects.
* **Automatic exposure:** follows the average (logarithmic, centre-weighted) brightness of the picture, between **Darkest** and **Brightest**, at the **Adaptation speed**. **Exposure** then corrects it.
* **Colour table (LUT):** a 3D `.cube` file, or an image of N slices side by side (1024 x 32), dropped under **Colour grading** and mixed in by **Table strength**. Applied after tone mapping, in display values. Sample: `Textures/Sky/teal_orange.cube`.
* The **Materials** scene shows paint, steel and gold from smooth to rough under the sample sky.
* **Colour grading** (in the tone mapping pass, after the lighting): **Temperature** (cold to warm), **Tint** (green to magenta), **Contrast** around middle grey, **Saturation** (0: black and white) and a **Vignette** (darker corners). The defaults change nothing; **Reset** brings them back.
* The Physics demo uses the sky and the fog.

## Particles

`ParticleEmitterComponent` makes fire, smoke, sparks, fountains, snow or magic (`Scene/Particles.h`).

* **Emission:** particles leave the entity along its up axis, in a cone, from a spawn sphere, at a rate per second, with bursts at each cycle, looping or once, up to a maximum count.
* **Each particle:** a lifetime, a speed, and a size that changes from start to end with random variation. Its colour and alpha change from start to end, with a short fade-in. It can spin, and gravity (negative: it rises) and drag apply.
* **World space or local:** in world space, particles stay where they were emitted when the entity moves (trails); in local space they move with it.
* **Look:**
  * camera-facing soft discs, drawn in the HDR pass after the opaque objects in one sorted draw, with premultiplied blending;
  * **Additive** particles add light (above intensity 1 they glow through the bloom), and the others cover what is behind them (smoke).
* **Scripts:** `Get<ParticleEmitterComponent>().Emit(30)` makes a burst now. `Particles::Restart(entity)` starts over.
* **Editor:**
  * Add Component → Particle System, and **Preset** for Fire, Smoke, Sparks, Fountain, Snow or Magic. Restart and Burst buttons, and a live count.
  * A selected emitter shows its cone. Particles move in edit mode too (a live preview), restart on Play and stop while the game is paused.
* **Demo** (`Scenes://Physics.tscene`): a campfire (flames, smoke, sparks, a warm point light) and a glowing trail behind the ball.

## Audio

TNgine plays sound with its own mixer (`Audio/`; stb_vorbis reads Ogg files). Output goes through WASAPI on Windows; on other platforms it is silent for now.

* **Clips:** WAV files (PCM 8 / 16 / 24 / 32 bits or 32-bit float) and **Ogg Vorbis** files, any rate, mono, stereo or surround (mixed down). They live in `Audio://` and are loaded once, then shared.
* **Streaming:** an Ogg longer than 20 seconds (music, ambience) is not decoded at load: each voice decodes it as it plays, a few thousand frames ahead, looping included. Only the compressed file is in memory (`AudioClip::OpenStream`, `AudioDecoder`).
* **Mixer:** any number of voices, with volume, pitch (playback speed) and looping. Voices are resampled to the device rate, gains glide (no clicks), and a soft limit replaces clipping.
* **3D sounds:**
  * attenuation in 1 / distance between the min and max distances, faded to silence near the max;
  * equal-power panning from the listener;
  * the listener is the game's camera while playing, and the editor camera otherwise.
* **`AudioSourceComponent`:** clip, volume, pitch, loop, play on start, 3D or flat, min / max distance.
  * **Effects:** a **Low-pass** (its cutoff in Hz: muffled, behind a wall, under water) and a **Reverb** send. Every source's send echoes in one room, set per scene in Environment > Audio (**Reverb room**: small room to cave; **Reverb damping**: hard to soft walls). The room is a Freeverb-like network (combs and allpasses), and its tail rings on after the sound ends.
  * A **High-pass** (cuts the lows below it: a radio, a telephone) and an **Echo** send: what is sent repeats after World > Sound > **Echo delay**, fainter each time (**Echo repeats**).
  * The whole mix goes through a three-band **equaliser** (World > Sound: lows under 250 Hz, mids, highs over 4 kHz, in dB).
  * The editor starts sources when the game starts (or when they appear or are activated while playing), moves them with their entity and applies inspector edits live.
  * Pause pauses the sound, and Stop silences everything.

```cpp
AudioEngine& audio = Application::Get().GetAudio();
audio.Play("Audio://chime.wav");                                       // a flat one-shot
AudioPlayParams p; p.Spatial = true; p.Position = { 3, 0, 0 };
AudioVoiceId v = audio.Play("Audio://engine.wav", p);                  // 3D; audio.GetMixer().SetPosition(v, ...)
```

* **Scripts:** `PlaySound(path, volume)`, `PlaySoundAt(path, position, volume)`, `StopSound(id)`, and `PlayAudioSource(volume)` (the entity's Audio Source once more, with its 3D settings, pitch and effects: `ImpactSound` uses it).
* **Editor:**
  * The content browser has an Audio folder and filter. A file shows its length and format, and double-click or Play previews it.
  * Drag a sound into the view to place an Audio Source: long files become a looping flat ambience, short ones a 3D one-shot. Drop it on an object to give that object the sound, or on the hierarchy to make a child.
  * The inspector has the source's settings, a Play button and a drop slot. A selected 3D source shows its distances as yellow rings.
  * Settings has a master volume and shows the output device.
* **Demo** (`Scenes://Physics.tscene`):
  * forest ambience;
  * crates and balls play a knock or a bounce when they hit, louder for harder hits (`ImpactSound` script);
  * the ball plays a sound when it jumps, and the paint zone chimes when something enters.

## Engine UI (native)

TNgine has its own UI system for game menus, HUDs and tools. Layers build it from `OnUI()`, and it is drawn from a cache (below):

```cpp
void OnUI(UI::Context& ui) override
{
    if (ui.BeginWindow("Settings", &m_ShowSettings))
    {
        ui.Heading("Audio");
        ui.SliderFloat("Master volume", m_Volume, 0.0f, 1.0f);
        ui.Toggle("Mute", m_Muted);

        ui.BeginRow();
        if (ui.Button("Apply", { .Width = UI::Size::Grow(), .Primary = true })) Apply();
        ui.Button("Cancel", { .Width = UI::Size::Grow() });
        ui.EndRow();

        ui.EndWindow();
    }
}
```

**Drawing cache.** The UI keeps its picture in a texture and puts it over the frame in one draw. Only what changed is drawn again: every element (a quad) gets a fingerprint, and the elements that appeared, went or changed since the last frame make a damaged rectangle. Only that rectangle is cleared and redrawn, with only the draw commands that reach it. A frame where nothing changed draws nothing into the cache, and the whole UI is redrawn on a resize and every few seconds. In the editor with the Profiler open (its graph and the FPS counter change every frame), about 5% of the screen is redrawn per frame instead of the whole UI. Live images (`ui.Image(texture, size, radius, true)`: a viewport or game view redrawn every frame) leave a hole in the cache and are drawn under it every frame. The cache is drawn premultiplied in the back buffer's format, so it blends exactly like drawing straight to the screen. The Profiler shows how much was redrawn, and Settings > **Cache the interface** turns it off for comparison. The UI's CPU work (layout, building the geometry) still runs every frame.

**Icons.** `UI::Icon` (chevrons, carets, close, check, plus, minus, search, dot) are drawn by the UI shader from distance functions, so they stay sharp at any size and DPI and need no font glyph: `ui.Symbol(UI::Icon::Search, 12, color)`, a button with `.Icon` (before the label, alone and centred when the label shows nothing: `ui.Button("###remove", { .Width = UI::Size::Fixed(24), .Icon = UI::Icon::Close })`) or `.TrailIcon` (a drop-down arrow at the right edge). Folds, close buttons, check boxes and drop-downs use them.

* **Hybrid model.** The API is immediate-style (`if (ui.Button(...))`). The calls build a tree of boxes, and `EndFrame()` runs a flex layout over it: fit / fixed / grow / percent sizes, padding, gap, alignment, justify, wrapping text, vertical scrolling, and floating boxes anchored to their parent (HUD corners, popups). Widget state persists by ID between frames (hover animations, window positions, z-order, scroll).
* **Widgets:**
  * containers: `BeginWindow` (draggable, closable, scrollable, resizable from the corner grip: double-click it for the default size; moved and resized edges snap to the screen edges and to other windows, side by side or aligned: `Theme::WindowSnap`, 0 turns it off), `BeginRow` / `BeginColumn` / `BeginBox`
  * ids: `"Label##id"` hides the suffix, and `"Undo (3)###undo"` keeps the id stable while the text changes
  * text: `Heading`, `Label`, `Text`, `TextWrapped`
  * controls: `Button`, `Checkbox`, `Toggle`, `SliderFloat`, `DragFloat` / `DragFloat3` (editor number fields: drag to change), `ProgressBar`, `InputText`
  * other: `Image` (any bindless texture), `Separator`, `Spacer`
* **Window layout.** `SaveLayout()` / `LoadLayout()` turn every window's position and size into text (one line per window) and back; windows are clamped back on screen when the display is smaller. `ResetLayout()` returns them to their `WindowOptions`. The editor keeps one layout per application next to the executable (`TNgine_Sandbox.layout`, `TNgine_Editor.layout`), with a Reset button in its settings.
* **Text input.** `InputText` is a field of one line, or of several (`.Lines = 4`: that many shown, it scrolls beyond; the Text Render inspector uses it).
  * **Editing:** UTF-8, blinking caret, horizontal scrolling, placeholder, password mode, maximum length.
  * **Mouse:** click to place the caret, drag to select, double-click to select all.
  * **Keyboard:** Shift+arrows / Home / End to select, Ctrl+arrows and Ctrl+Backspace/Delete to move or delete by word, Ctrl+A / C / X / V (Cmd on macOS).
  * **Several lines:** Enter starts a line and Ctrl+Enter is done; Up / Down go to the line above or below at the same column, Home / End to the ends of the line (Ctrl: of the text); a selection is drawn on each line it covers; pasted line breaks are kept.
  * **Focus:** Tab moves to the next field. Enter submits (`IsLastItemSubmitted()`); Escape or a click elsewhere leaves the field. `SetKeyboardFocus()` focuses a field from code.
* **Keyboard and gamepad navigation** (`SetNavigation(true)`: on in games, off in the editor, whose arrows do other things): Tab / Shift+Tab go through the buttons, checkboxes and fields in order; the arrows, the D-pad or the left stick (repeating while held) go to the nearest one that way; Enter, Space or A press the one with the frame around it; Escape or B puts the frame away, and moving the mouse too. `SetNavigationFocus("Resume")` puts it on a button (a menu that just opened). The keys it uses are not passed on.

  ```cpp
  ui.InputText("Chat", m_Message, { .Placeholder = "Say something" });
  if (ui.IsLastItemSubmitted()) Send(m_Message);
  ```
* **Themes.** `UI::Theme` holds every colour and size in one place; `Theme::Dark()` and `Theme::Light()` are built in.
* **Rendering.** It goes through the RHI only and draws one quad per primitive. The fragment shader evaluates rounded rectangles, borders, soft shadows and SDF text analytically, so everything is anti-aliased at any size and DPI. A whole UI is one draw call per clip rectangle. The shaders (`Shaders/Engine/ui.*`) are hot reloadable.
* **Fonts.** TrueType fonts are baked once into a signed distance field atlas (stb_truetype), with UTF-8, kerning and word wrapping. Put your font in `Content/Assets/Fonts/Default.ttf`; otherwise a system font is used (Segoe UI, DejaVu/Liberation, Helvetica/Arial).
* **Input.** `Application::IsUIUsingMouse()` / `IsUIUsingKeyboard()` tell gameplay code to ignore clicks over the UI or typing in a field. The engine shortcuts (F5, F10, F11) already do this.

## Writing a game

```cpp
#include <Engine/TNgine.h>
using namespace TNgine;

class GameLayer : public Layer
{
    Ref<ReloadablePipeline> m_Pipeline;

    void OnAttach() override
    {
        GraphicsPipelineDesc desc;
        desc.Rasterizer.Cull = CullMode::None;
        m_Pipeline = Application::Get().GetShaderLibrary()
            .CreatePipeline(desc, "Shaders://triangle.vert", "Shaders://triangle.frag");
    }

    void OnUpdate(Timestep dt) override { /* game logic */ }

    void OnRender(RHICommandList& cmd) override
    {
        cmd.BeginRendering({});               // clear the back buffer
        cmd.BindPipeline(m_Pipeline->Get());  // always the latest hot-reloaded version
        cmd.Draw(3);
        cmd.EndRendering();
    }
};

class Game : public Application
{
public:
    Game(const ApplicationSpecification& spec) : Application(spec) { PushLayer<GameLayer>(); }
};

Application* TNgine::CreateApplication(int argc, char** argv)
{
    ApplicationSpecification spec;
    spec.Name = "My Game";
    spec.CommandLineArgs.assign(argv + 1, argv + argc);
    return new Game(spec);
}

#include <Engine/EntryPoint.h>
```

## Editor

The editor is a library (`Editor/`, target `TNgine::Editor`): any game pushes an `EditorLayer` and gets scene editing and Play / Stop around its own content. The game only says where its scene lives, which script module it uses, what the default scene contains and what extra UI it draws:

```cpp
#include <Editor/EditorLayer.h>

EditorSettings settings;
settings.ScenePath = "Scenes://MyGame.tscene";      // Ctrl+S / Ctrl+L
settings.Scripts = myScriptModule;                  // optional (ScriptModuleDesc)
settings.PlayOnStart = true;                        // a game starts playing; a tool starts editing
settings.BuildDefaultScene = [](EditorLayer& editor)
{
    editor.CreateMeshEntity("Ground", "plane", { 0, 0, 0 }, { 0.4f, 0.45f, 0.4f, 1.0f });
    editor.ImportModel("Models://Table/table.gltf", { 0, 0, 0 });
};
settings.DrawGameUI = [](EditorLayer& editor, UI::Context& ui) { /* HUD, menus */ };
PushLayer<EditorLayer>(std::move(settings));
```

**Layout (Unity / Unreal style).** A **menu bar** (File, Edit, Entity, Window, Help) and an icon **toolbar** on top (Save, Undo / Redo / history, Add, Play / Pause / Step / Stop with the play mode, Build, and the Animator, Profiler, Input and Settings windows), the **Hierarchy** on the left, the **3D viewport** in the middle (the scene is rendered into a texture of exactly the panel's size; picking, gizmos and the camera work inside it), the **Inspector** on the right, with the scene's light, sky, fog and picture in its **World** tab, the **Content browser** and the **Console** at the bottom, and a **status bar** (last message, entities, draws, lights, scripts, saved or not). File > New scene and Save scene as ask for a name. The splitters between panels resize them; their sizes are kept with the window layout. Dark and light themes (Settings > Appearance); everything is drawn from `UI::Theme`, and the icons by the UI shader (`UI::Icon`, `ui.frag`). `Editor/EditorChrome.cpp` has the bars, tabs and each component's icon and colour. `EditorSettings::DockedLayout = false` gives the older floating-window layout over a full-window scene.

* **Content browser:** every scene, prefab, model and texture of `Content/Assets`, as tiles with a **preview**, the name and the type (colour-coded), filtered by type or by a search. Previews are rendered by the editor (`ThumbnailCache`): textures show themselves; models, prefabs and scenes are rendered once into a small image, framed on their meshes, one per frame. Saving a prefab or a scene renders its preview again.
* **Drag and drop:**
  * from the content browser **into the viewport**: a model or a prefab is placed where the mouse points (on an object, else on the ground); a texture dropped on an object goes into its current texture slot; a scene opens;
  * from the **hierarchy into the content browser**: the entity (with its children) is saved as `Prefabs://<name>.tprefab`, and its tile appears.
  * Double-click a tile does the same at the camera target (or on the selection, for a texture).
* **Keyboard layouts in the engine:** `Input::LetterKey` / `IsLetterDown` give the key that types a letter on the current layout (shortcuts), while `Key::W` & co. stay physical positions (movement).
* **Engine UI pieces** used for it, available to games too: `UI::Context::BeginDragSource` / `AcceptDrop` / `IsDropHovered` (typed payloads with a label next to the cursor), `Splitter`, `BeginButtonBox` (clickable boxes with any content), `GetBoxRect`, popups and context menus (`OpenPopup` / `BeginPopup` / `MenuItem` / `MenuSeparator`), `IsLastItemRightClicked` / `IsLastItemDoubleClicked`, `SetTooltip`, `PeekInteraction` (hover / press state before building a widget, to style it), `AnimateTowards` (eased values by key) and `GetCursor` (the application shows the requested cursor).

* **Docking:** the Profiler, Animator, Input, Settings, Engine stats and Shader hot reload windows go into the panels as tabs, like Unity's. Drag a window by its title bar over the left, right or bottom panel: they light up, and the one under the mouse takes it. Drag its tab out of the panel to float it again (where it is let go of), or onto another panel; its cross closes it. Where each one is stays from one run to the next (with the window layout). `Editor/EditorDocking.cpp`; windows join with `BeginPanel` / `EndPanel` in place of `BeginWindow` / `EndWindow`.
* **View modes** (the view's second menu, like Unreal's; Alt+2 to Alt+7), for the scene view (the game stays lit):
  * **Lit**, **Unlit** (colours only), **Wireframe** (every triangle's edges, a colour per object) and **Lighting only** (every surface white: only the light, its shadows and the sky's light show).
  * What the surfaces are made of, as the shaders see it: **Base colour**, **Normals** (world: x red, y green, z blue), **Roughness**, **Metallic**, **Ambient occlusion** (the material's and the picture's).
  * What it costs: **Light complexity** (how many lights each pixel looks at, from the light grid: black none, then blue, green, yellow, red, white for 16 and more), **Overdraw** (how many surfaces are drawn on each pixel, hidden ones included: 10 and more is white) and **Shadow cascades** (the sun's maps, nearest red). A legend under the view gives the scale, and the most lights in one place.
  * These views show the values as they are: no exposure, tone curve, bloom or anti-aliasing in the way (`SceneRenderSettings::ViewMode`, `mesh.frag`).
* **Viewport camera (Unity / Unreal controls):** right mouse to look around, with W A S D / Q E to fly (Shift: faster, wheel while flying: speed); middle mouse to pan; wheel to zoom; Alt + left mouse to orbit; **F** frames the selection (animated). Over the view, on the left: the point of view and what is shown (grid, colliders, frame rate); on the right: Move / Rotate / Scale, world or local axes, pivot or centre, Snap (Ctrl inverts it), Focus, Maximize, fly speed.
* **Hierarchy:** foldable tree with each entity's icon and type (or script), an eye to hide it with its children, search field (flat list of matches), drag an entity onto another to parent it (onto the empty part to un-parent; it keeps its place in the world), double-click to rename, right-click menus (rename, duplicate, copy / paste, delete, focus, unparent, save as prefab, add child; on the empty part: create empty / cube / sphere / plane / lights / camera).
* **Inspector:** each property on a line, its name then its value, in foldable component sections (the fold state is per component type) with a menu behind the dots (copy, paste, reset, remove), colour fields as swatches with a picker (hue / saturation / value, RGB, hex, presets), texture slots that take a texture dropped from the content browser, every built-in component, Add Component.
* **Console** (tab next to Content): the engine log (`Core::LogHistory`, fed by every `CLOG_*`), newest first, with Info / Warnings / Errors filters and counts, a text filter and Clear; the tab shows the number of errors.
* **Content browser folders:** the top level shows the content folders (Scenes, Prefabs, Models, Textures); double-click a folder to open it, the path bar (Content > Models > Table) and the folder tree on the left go anywhere, Add > New folder creates one. Drop a file on a folder to move it there, an entity to save it as a prefab there. **Filter** at the top level lists every file of that type; the search looks everywhere.
* **Content browser right-click menu:** open / place / apply, rename (inline, folders too), duplicate, delete (to the recycle bin, after a second click), show in the file browser, copy the path.
* **Feedback (UX):**
  * tiles lighten smoothly under the mouse, darken while pressed, and the selected one is lit in the accent colour with a stronger border and a shadow; folders and files alike;
  * tooltips after a short rest on toolbar buttons, viewport tools, hierarchy rows (what the entity has) and tiles (path, type, what a double-click does);
  * the mouse cursor follows what is under it: a hand on clickable things, a text cursor in fields, resize arrows on splitters, number fields and window grips;
  * every status message also pops up as a toast in the corner of the viewport (red border for failures), fading out after a few seconds;
  * play mode tints the toolbar and outlines the viewport.
* **Asset inspector:** clicking a file in the content browser shows it in the inspector: large preview, type, path, size, and per type the resolution (textures), nodes and meshes (models) or entity count (prefabs, scenes), with Open / Place / Apply and Show file. Selecting an entity brings the entity inspector back.
* **Keyboard focus:** the panel clicked last gets the keys. Hierarchy: Up / Down move the selection, Left / Right fold / unfold, F2 renames. Content browser: arrows move the selection, Enter opens / places, F2 renames, Delete twice moves the file to the recycle bin.
* **Play modes (Unity / Unreal):** the editor opens in edit mode. The viewport has **Scene / Game** tabs: the scene view (editor camera, selection, gizmos) also works while playing, the Game tab shows the primary camera (a preview in edit mode). The play mode menu next to Play: in the viewport (Game tab), maximized (panels hidden until Stop) or in a separate, resizable **Game window** while the viewport keeps the scene view.
* **Pause and Step:** while playing, Pause freezes the game, its physics and its sounds (Ctrl+Shift+P). **Step** advances it by exactly one frame, 1/60 s of physics, scripts and sound (Ctrl+Alt+P), like Unity's.
* **Game input focus:** scripts get the keyboard and mouse only while the game has the focus: on Play (an option), by clicking in the game view or the Game window. **Escape** or a click in the editor gives them back; the HUD, the viewport outline and a hint show who has them. Editor shortcuts without Ctrl wait while the game has the focus.
* **Multi-selection:** Ctrl+click adds / removes (hierarchy and viewport), Shift+click selects a range in the hierarchy. Every selected entity is outlined; the gizmo moves, turns and scales them as a group around the primary one; Delete, Duplicate, Copy / Paste act on all; the inspector edits the primary.
* **Multi-object editing:** with several entities selected, the inspector shows the components they all have; a field shows the shared value, or a dash (—) where they differ (per axis for positions, rotations and scales; a faint fill for sliders; a dash in checkboxes and colour swatches). Editing a field writes it to all of them; Remove removes the component from all. Ctrl+A selects every entity the hierarchy shows.
* **Content browser multi-selection:** Ctrl+click adds / removes files and folders, Shift+click selects a range, Ctrl+A selects every tile shown. Dragging a selected tile drags the whole selection: onto a folder to move them, into the viewport to place every model / prefab side by side. Duplicate / Delete (menu or Delete twice) act on all; the inspector sums the selection up (counts by type, total size, Place all).
* **Active entities:** the checkbox before the name, the eye in the hierarchy (or Activate / Deactivate in the hierarchy menu) switches an entity off with its children: not drawn, not clickable in the view, no script running, a dimmed row in the hierarchy (`TagComponent::Active`, `Scene::IsActive`, saved as `"active": false`). An inactive camera is not the primary one.
* **Add Component:** a searchable menu (name or keywords: "lamp", "sun", "pbr"...) of the components the entity doesn't have yet; with several entities selected it adds to every one that lacks it.
* **Frame all:** Shift+F frames every active mesh (large flat grounds left out).
* **Views:** the view's first menu switches Perspective / Orthographic and jumps to Top, Front and Right orthographic views (animated); numpad 7 / 1 / 3 do the same (Ctrl: the opposite side), numpad 5 toggles the projection. Shadows follow orthographic cameras too (`ComputeShadowCascades` handles both projections).
* **Drop to floor:** End moves each selected entity down until its lowest point touches what is under it (or the ground plane), like Unreal.
* **Box selection:** in the scene view, press in empty space and drag a box: the meshes (by their centre), lights and cameras inside it get selected (Ctrl adds to the selection).
* **Component menu:** right-click a component's header in the inspector to copy its values, paste them onto every selected entity, reset it to its defaults (a renderer keeps its mesh) or remove it (`SceneSerializer::SaveComponent` / `LoadComponent` move one component as JSON).
* **Scripts from the editor:** the Script section has a class picker (searchable list of the module's scripts) and an **Open** button that opens the script's `.cpp` in your code editor. **Add Component** lists every script class too. **New C++ script...** (in both menus) asks for a class name, writes `<Name>.cpp` from a template into the script folder, attaches it and opens it. Live coding compiles it and the inspector shows "Compiling..." until its fields appear (`ScriptEngine::CreateScript`, `FindScriptSource`, `Platform::OpenWithDefaultApp`).
* **Shared materials** (`.tmat` in `Materials://`, `Scene/MaterialAsset.h`), like Unity's:
  * In a Mesh Renderer, **Save as material** writes the renderer's material to a file and links it. Drop a `.tmat` onto the renderer's material slot, onto an object in the view, or use the content browser's Apply to selection.
  * Edits made on any linked renderer change the material for every object using it. The file is saved a moment after the last change, and **Unlink** keeps the values as the renderer's own.
  * The content browser has a Materials folder and filter, with sphere thumbnails of the materials.
  * In the Physics demo, every crate uses `Materials://Crate.tmat`.
* **Transparency** (`MaterialParams::Alpha`, imported from glTF's `alphaMode`, `alphaCutoff` and `doubleSided`): **Opaque**; **Cut-out** (holes where the colour alpha times the texture alpha is below the cutoff, with holes in the shadow too: leaves, fences); **See-through** (blended over the solid things, drawn far to near, no shadow: glass, water). **Double-sided** draws both faces, lit on the side seen. In the Physics demo, a glass pane stands by the door and a wire fence behind the crates (`Textures://fence.png`).
* **Profiler** (toolbar button or Ctrl+7, `Core/Utils/Profiler.h`), like Unity's CPU profiler: a bar per frame for the last 160 frames, stacked by section (animation, physics, scripts, particles, audio, scene render, UI, waiting for the GPU, present), with 60 and 30 FPS lines. A table lists each section's last, average and worst time. **Pause** freezes the graph to look at a spike. Code adds its own sections with `TNGINE_PROFILE("Name");` (a scope; sections may nest). Below it, the **GPU** part: the time the graphics card spent on each `TNGINE_GPU_SCOPE(cmd, "Name")` (shadows, local shadows, scene, bloom, post process, UI) and on the whole frame, from timestamp queries read back once the frame has finished (`RHIDevice::GetGpuTimings`, `GetGpuFrameTime`; `RHICapabilities::Timestamps`). The times are smoothed so they can be read.
* **Hierarchy order:** drag an entity onto another row's top or bottom edge to put it before or after it. A line shows where it will go, and onto an open parent's bottom edge it becomes the first child. Dropping in the middle of a row makes it a child. Move up / Move down are in the right-click menu. Duplicates appear right after their original. The order is saved with the scene (children in order, roots by `RelationshipComponent::Order`, `Scene::MoveEntity`).
* **Assets into the hierarchy:** drop models and prefabs from the content browser onto an entity to place them as its children, or onto the empty part of the hierarchy to place them at the scene root.
* **Editor preferences** (Settings window, kept with the window layout): snap steps for moves and rotations, grid spacing and extent, default fly speed.
* **Gizmo space:** World or Local axes (toolbar button, X): local moves and rotates along the object's own axes (scale always is local).
* **Gizmo pivot (Center / Pivot, Z):** with several entities selected, Center puts the gizmo at their centre (the average of their positions: x = 10 and x = -10 give x = 0); moving moves them all, rotating turns them around that centre, scaling spreads them from it. Pivot keeps the gizmo on the active entity and the others follow it.
* **Undo history:** the History menu lists every step by name ("Edit Player", "Create Cube", "Delete Lamp", "Re-parent Lamp", "Environment"...), past and future; click one to go back (or forward) to it.
* **Shortcuts** follow the letters printed on the keyboard (AZERTY, QWERTZ...; flying uses key positions, so W A S D = Z Q S D on AZERTY): Ctrl+S / Ctrl+L save / load, Ctrl+P play, Ctrl+Z / Ctrl+Y undo / redo, Ctrl+D duplicate, Ctrl+C / Ctrl+V copy / paste entities, Del delete, F focus, Shift+F frame all, End drop to floor, numpad 7 / 1 / 3 / 5 views, F2 rename, W / E / R tools, X local / world, Esc releases the game's input.
* **Edit mode:** click to select (shape outline), gizmos, grid and symbols for cameras and lights, glTF import, undo / redo, unsaved-changes marker.
* **Play mode:** scripts run from the scene's primary camera; Stop restores the edited scene (same UUIDs, the selection survives); saving is only allowed in edit mode.
* **Panels:** Hierarchy (entity commands, Environment: exposure, tone mapping, bloom), Inspector, Content browser (new scene / save as), Settings (F2: VSync, anti-aliasing, theme, script rebuild, shader reload, plus the game's own section), and from Settings the **Engine stats** and **Shader hot reload** windows.
* **Assets window (floating layout):** lists `Scenes://`, `Prefabs://`, `Models://` and `Textures://` (refreshed on demand). Click a scene to open it, a prefab or a model to place it at the camera target ("Save as prefab" turns the selection into one), a texture to apply it to the selected mesh's current texture slot; New / Save as take a name ("Level 2") or a path. Opening, loading or resetting over unsaved changes asks for a second click.
* `GetScene()`, `GetAssets()`, `GetRenderer()`, `GetScripts()`, `Select()`, `Play()` / `Stop()`, `OpenScene()` / `NewScene()` / `SaveSceneAs()` give games and tools access to everything the editor holds.

**Standalone player.** `TNginePlayer` (`Player/`) plays a scene as a game, without the editor. The primary camera fills the window, scripts get all the input, and `OnGUI` is the interface. Physics, sounds, particles, animations and `LoadScene` work as in the editor's play mode, which shares the same loop (`Engine/SceneRuntime`, `Engine/GameLayer`).

```
TNginePlayer Physics                      # Scenes://Physics.tscene with the SandboxScripts module
TNginePlayer Level1 --scripts MyScripts --fps
```

A `game.json` next to the executable gives the defaults: `{ "title", "startScene", "scripts", "width", "height", "showFps", "quality", "renderScale" }`.

**Build game.** The editor's **Build** button (edit mode) writes a folder that runs on its own, `Builds/<Game name>/` next to the editor:
* the player, named after the game (`PhysicsDemo.exe`);
* the script module;
* the content: the build's copy with its compiled shaders, refreshed with the newest scenes, prefabs, models, textures, materials and sounds;
* a `game.json` that starts on the scene being edited (saved first).

**Build and Run** starts the game right away; **Build** shows the folder.

**Standalone editor.** `TNgineEditor` (`EditorApp/`) is the editor on its own, for any scene of the project, with the Assets window open:

```
TNgineEditor [scene] [--scripts <module>] [--no-scripts]
TNgineEditor Sandbox                             # the Sandbox scene with its scripts (live coded)
TNgineEditor Level2                              # Scenes://Level2.tscene (a starter scene if it does not exist)
```

The project's script module (`SandboxScripts`) is loaded by default, with live coding. Saving a script rebuilds and reloads it, in edit mode as well as in play mode. `--scripts` loads another built module as it is (no live coding), and `--no-scripts` loads none.

`Sandbox/SandboxApp.cpp` (about 170 lines: its default scene, its script module and a chat demo in the settings) is a complete example:
* an ECS scene driven by C++ scripts with live coding (orbit camera, WASD player, spinning parent with an orbiting child, crates spawned with E from the `Prefabs://Crate.tprefab` prefab);
* the editor (`EditorLayer`), starting in play mode, with an engine UI HUD;
* the scene loaded from `Content/Assets/Scenes/Sandbox.tscene` (Save / Load / Reset buttons, Ctrl+S / Ctrl+L);
* Play / Stop / Pause (Ctrl+P): Stop restores the edited scene, edit mode has a free camera, and saving is only allowed in edit mode;
* scene editing: click an object in the view to select it (shape outline), W / E / R gizmos to move / rotate / scale (Ctrl snaps), a grid in edit mode, New / Duplicate (Ctrl+D) / Delete (Del) entities, and an Inspector for every built-in component (name, transform in degrees, mesh and colour, camera, light, script class), with Add / Remove component, and undo / redo (Ctrl+Z / Ctrl+Y) with an unsaved-changes marker;
* a textured, normal-mapped table imported from glTF (`Content/Assets/Models/Table`), an Import field for any `.gltf` / `.glb`, and material editing in the inspector (metallic, roughness, emissive, one texture picker per map);
* two rows of PBR sample spheres (gold and plastic, polished to rough), an emissive moon, cascaded sun shadows, a cyan point light over the spheres and a pink spotlight on the player's start, and HDR rendering with bloom (the moon glows) and tone mapping (the HUD shows shadow draw calls and lights);
* Engine stats and shader reload windows.

## Architecture

```
 Sandbox / your game ──► Editor ── EditorLayer: scene editing, Play / Stop, panels (optional)
                           │
                           ▼
                         Engine ── Application, Layer stack, main loop, EntryPoint
                           │
                           ├──► UI ────── Native: Context (layout, widgets), Font (SDF), DrawList, UIRenderer
                           │
                           ├──► Scripting ─ ScriptEngine: loads / rebuilds / hot reloads C++ script modules
                           │    ScriptAPI ─ Script base class + IScriptHost (header only, for modules)
                           │
                           ├──► Scene ─── Scene / Entity / components (EnTT), SceneRenderer, serializer,
                           │              undo history, picking, gizmo, model instances
                           │
                           ├──► Render ── ShaderCompiler (glslc), ShaderLibrary (hot reload), Mesh,
                           │              AssetManager: textures (stb_image, mipmaps), glTF models
                           │
                           ├──► RHI ───── abstract device / buffers / textures / shaders /
                           │      ▲       pipelines / command lists + backend registry
                           │      │
                           │   Backends/Vulkan  (Backends/D3D12, Backends/OpenGL: future)
                           │
                           ├──► Platform ─ window (GLFW), input, VFS, file watcher, OS utils
                           └──► Core ───── types, logging, containers, memory, threads, events
```

* **Runtime backend selection.** Every compiled backend registers itself in `RHIBackendRegistry`. `Backend::Auto` picks the best one for the platform and falls back to the next if device creation fails.
* **Engine code never sees an API.** Game and renderer code only use `RHI/*.h`. The window gives backends what they need (Vulkan surface, HWND, GL context) through `IWindow`.
* **Frames in flight.** The CPU records frame N+1 while the GPU renders frame N. Destroyed resources go through a deletion queue, so releasing a `Ref<>` mid-frame is always safe.
* **Dynamic rendering.** There are no render pass or framebuffer objects. Image layout transitions are tracked and inserted automatically: a sampled render target is readable right after `EndRendering()`.
* **Bindless resources.** Every sampled texture, sampler and storage buffer gets an index in a global table, bound once per frame.
  * Shaders read them by index: `SampleTexture(tex, smp, uv)` and `TNG_BUFFER_ARRAY(Type, name)` in `Shaders/Engine/bindless.glsl`.
  * All pipelines share one layout with 128 bytes of push constants, so there are no per-draw descriptor sets.
* **Memory.** Vulkan Memory Allocator is used, with persistently mapped upload buffers and dedicated allocations for render targets.
* **Persistent pipeline cache.** It is stored in `Cache/pipeline_cache.bin`, so later launches create pipelines faster.
* **GPU instancing.** The scene renderer stores the objects in draw order, so every run of the same mesh, pipeline and shadow kind is one instanced draw: the shaders read object `pc.objectIndex + gl_InstanceIndex`, and each copy keeps its own matrix and material. Instancing is automatic, with nothing to set up. A pile of 400 bodies is 4 draws (+8 shadow) instead of about 400, and the HUD shows how many objects were instanced.
* **Frustum culling.** Objects whose bounding sphere is out of the camera's view are not drawn (`Scene/Frustum.h`: the six planes of the view-projection matrix). Each shadow cascade skips what its box cannot see from the side (anything between it and the light still casts), and spot and point light shadows only draw the casters within the light's range, so off-screen objects still throw their shadows on screen. The HUD shows how many objects were culled.
* **World matrix cache.** `Scene::GetWorldMatrix` keeps each transform's local and world matrices (`TransformComponent::Cache`) and reuses them while its position, rotation, scale and its parents' worlds stay the same. Nothing has to mark a transform as changed. For 20000 entities in 100-deep hierarchies, the world matrices take 10 ms instead of 60 ms (Release).

### Conventions (identical on every backend)

* Right-handed world space; the camera looks down −Z.
* NDC is **Y-up** (the Vulkan backend flips its viewport).
* Clip-space depth is in **[0, 1]**.
* The back buffer is **sRGB**: shaders output linear colour.

## Roadmap

* Engine UI:
  * IME (Asian input methods), word wrap in text fields
  * docking for games (the editor's windows dock into its panels), splitting a panel in two
  * UI loaded from files and a visual editor
* Ready-made compressed textures (KTX2, DDS), HDR ones (BC6H)
* D3D12 and OpenGL backends
* Animation: retargeting (a clip of one skeleton on another)
* Order-independent transparency (overlapping see-through surfaces of one object can sort wrongly)
* Reflection probes updated while playing (realtime), and their diffuse light
* Editor: several open scenes, live coding of game scripts from the standalone editor
* Physics: concave models that move (several hulls each), islands
* Audio: MP3, ALSA / CoreAudio output, occlusion by geometry
