# Adding a graphics backend

Each backend is an independent static library that implements the abstract
interfaces of `RHI/` and registers a factory. Several backends can be built into
the same executable; the application picks one at runtime.

`Backends/Vulkan` is the reference implementation.

## Checklist (example: Direct3D 12)

1. **Folder.** Create `Backends/D3D12/` with a `CMakeLists.txt`:

   ```cmake
   tngine_add_module(D3D12Backend
       PUBLIC_DEPS  TNgine::Core TNgine::Platform TNgine::RHI
       PRIVATE_DEPS d3d12 dxgi dxguid)
   ```

   The root `CMakeLists.txt` adds it automatically when `ENGINE_ENABLE_D3D12=ON`,
   and `Engine/CMakeLists.txt` already links `TNgine::D3D12Backend` and defines `TNGINE_RHI_D3D12`.

2. **Public header.** Add `D3D12Backend.h`, free of any D3D include:

   ```cpp
   namespace TNgine::D3D12 { void RegisterBackend(); }
   ```

   `Engine/BackendRegistration.cpp` already calls it under `#if defined(TNGINE_RHI_D3D12)`.

3. **Implement the interfaces.**

   | RHI interface | Notes |
   |---------------|-------|
   | `RHIDevice` | device, swapchain (`IWindow::GetNativeHandles().Window` gives the HWND), frames in flight, deferred deletion |
   | `RHIBuffer`, `RHITexture`, `RHIShader`, `RHIPipeline` | `GraphicsPipelineDesc` maps to a PSO + root signature (push constants → root constants) |
   | `RHICommandList` | `BeginRendering` → `OMSetRenderTargets` + clears + resource barriers |

   `GetShaderFormat()` returns `ShaderFormat::DXIL`. Add a DXIL path in
   `Render/Shaders/ShaderCompiler.cpp`, either DXC on HLSL sources or SPIR-V → HLSL through SPIRV-Cross.

4. **Register.**

   ```cpp
   void TNgine::D3D12::RegisterBackend()
   {
       RHIBackendRegistry::Register(Backend::DirectX12, [](const RHIDeviceDesc& desc) -> Scope<RHIDevice> {
           auto device = std::make_unique<D3D12Device>();
           return device->Initialize(desc) ? std::move(device) : nullptr;
       });
   }
   ```

   Returning `nullptr` on failure lets the engine fall back to the next backend.

## OpenGL specifics

* The window must own a GL context. The application already requests one
  (`WindowClientAPI::OpenGL`) when `Backend::OpenGL` is selected. Use
  `IWindow::MakeContextCurrent / SwapBuffers / SetSwapInterval / GetGLProcAddressFunc`.
* Use `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)` to keep the engine's [0, 1] depth convention.
* Shaders: SPIR-V through `GL_ARB_gl_spirv` (GL 4.6), or GLSL generated with SPIRV-Cross for macOS (GL 4.1).

## Conventions every backend must respect

* NDC is Y-up and depth is in [0, 1]. `FrontFace::CounterClockWise` means CCW with Y-up.
* Releasing the last `Ref<>` to a resource must be safe at any time; defer the real destruction until the GPU is done with it.
* Resource state transitions are the backend's job: users never write barriers.
