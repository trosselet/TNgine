tngine_add_module(Scripting
    PUBLIC_DEPS
        TNgine::Core
        TNgine::Platform
        TNgine::Scene
    PRIVATE_DEPS
        sol2_headers
)

if(MSVC)
    # sol2 is template heavy.
    target_compile_options(Scripting PRIVATE /bigobj)
endif()
