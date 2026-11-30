# Standalone editor executable: TNgineEditor [scene] [--scripts <module>]
file(GLOB EDITOR_APP_SOURCES CONFIGURE_DEPENDS *.cpp *.h)

add_executable(TNgineEditor ${EDITOR_APP_SOURCES})
target_link_libraries(TNgineEditor PRIVATE TNgine::Editor)
set_project_warnings(TNgineEditor)
set_target_properties(TNgineEditor PROPERTIES FOLDER "Applications")

set(CONTENT_DIR "${PROJECT_SOURCE_DIR}/Content/Assets")
tngine_copy_content(TNgineEditor SOURCE_DIR "${CONTENT_DIR}")
tngine_compile_shaders(TNgineEditor SOURCE_DIR "${CONTENT_DIR}/Shaders")

# Both executables copy the same content next to them: build them one after the other.
if(TARGET Sandbox)
    add_dependencies(TNgineEditor Sandbox)
endif()

# The Sandbox's scripts, loaded and live-coded by default (--scripts picks another module).
if(TARGET SandboxScripts)
    tngine_use_script_module(TNgineEditor SandboxScripts SOURCE_DIR "${PROJECT_SOURCE_DIR}/Sandbox/Scripts")
endif()
