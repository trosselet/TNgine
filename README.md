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
| `ENGINE_ENABLE_LTO` | OFF | Link-time optimisation (Release) |
| `ENGINE_ENABLE_ASAN` | OFF | AddressSanitizer (MSVC, GCC, Clang) |
| `ENGINE_WARNINGS_AS_ERRORS` | OFF | |

## Running the Sandbox

| Input | Action |
|-------|--------|
| edit any file in `Content/Assets/Shaders/` | shader recompiled in the background and swapped live |
| `F5` | reload every shader |
| `V` | toggle VSync |
| `F10` / `F11` | borderless / fullscreen (press again for windowed) |
| `Esc` | quit |

Command line: `--vulkan`, `--d3d12`, `--opengl`, `--novsync`, `--validation`, `--no-validation`, `--no-hot-reload`.

## Shader hot reload

1. On startup, shaders are compiled from source at runtime with `glslc` (results cached in `Cache/Shaders`, so unchanged shaders load instantly).
2. A background thread watches the content folders (`ReadDirectoryChangesW` / `inotify` / `FSEvents`).
3. On a change, every shader depending on the file is recompiled **on a worker thread**. This includes shaders that `#include` it, since dependencies come from `glslc -MD`.
4. When compilation succeeds, the new shader replaces the old one, and every `ReloadablePipeline` using it is rebuilt. The old GPU objects are destroyed only once no in-flight frame uses them.
5. When compilation fails, the error is logged and the previous version keeps rendering, so a typo never crashes the game.

In development builds the engine reads `Content/Assets` **directly from the repository**, so there is nothing to copy or rebuild. The copy next to the executable, plus the build-time `.spv` files, are the fallback for running elsewhere.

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

`Sandbox/SandboxApp.cpp` is a complete example (vertex/index buffers, depth buffer, push constants).

## Architecture

```
 Sandbox / your game ──► Engine ── Application, Layer stack, main loop, EntryPoint
                           │
                           ├──► Render ── ShaderCompiler (glslc), ShaderLibrary (hot reload)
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
* **Dynamic rendering.** There are no render pass or framebuffer objects. Image layout transitions are tracked and inserted automatically.
* **Memory.** Vulkan Memory Allocator is used, with persistently mapped upload buffers and dedicated allocations for render targets.
* **Persistent pipeline cache.** It is stored in `Cache/pipeline_cache.bin`, so later launches create pipelines faster.

### Conventions (identical on every backend)

* Right-handed world space; the camera looks down −Z.
* NDC is **Y-up** (the Vulkan backend flips its viewport).
* Clip-space depth is in **[0, 1]**.
* The back buffer is **sRGB**: shaders output linear colour.

## Roadmap

* `ImGuiLayer` overlay (hooks are ready: `Layer::OnUIRender`, `RHICommandList::GetNativeHandle`, mouse/keyboard/char events)
* Descriptor / bindless resource binding, sampled textures, uniform buffers
* D3D12 and OpenGL backends
* Asset pipeline (glTF meshes, textures) and ECS scene (EnTT)
