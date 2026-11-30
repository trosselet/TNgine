# TNginePlayer: a scene played as a game, without the editor (what "Build game" ships).
#   TNginePlayer [scene] [--scripts <module>]      (defaults: game.json next to the executable)
file(GLOB PLAYER_SOURCES CONFIGURE_DEPENDS *.cpp *.h)

add_executable(TNginePlayer ${PLAYER_SOURCES})
target_link_libraries(TNginePlayer PRIVATE TNgine::Engine)
set_project_warnings(TNginePlayer)
set_target_properties(TNginePlayer PROPERTIES FOLDER "Applications")

set(CONTENT_DIR "${PROJECT_SOURCE_DIR}/Content/Assets")
tngine_copy_content(TNginePlayer SOURCE_DIR "${CONTENT_DIR}")
tngine_compile_shaders(TNginePlayer SOURCE_DIR "${CONTENT_DIR}/Shaders")

# The executables copy the same content next to them: one after the other.
if(TARGET TNgineEditor)
    add_dependencies(TNginePlayer TNgineEditor)
endif()
if(TARGET SandboxScripts)
    add_dependencies(TNginePlayer SandboxScripts)
    target_compile_definitions(TNginePlayer PRIVATE TNGINE_DEFAULT_SCRIPT_MODULE="SandboxScripts")
endif()
