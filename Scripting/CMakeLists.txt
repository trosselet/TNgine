# Engine side of C++ scripting: loads, runs and hot reloads script modules.
tngine_add_module(Scripting
    PUBLIC_DEPS
        TNgine::Core
        TNgine::Platform
        TNgine::Scene
        TNgine::ScriptAPI
)
