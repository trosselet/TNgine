# Strates: a voxel sandbox game made with TNgine.
#
# The game is a project of its own. It uses the engine as a library, the way any game outside this
# repository would, so nothing outside Content/Strates knows about it or has to change for it.
#
#   cd Content/Strates
#   cmake --preset windows
#   cmake --build --preset windows-release --parallel 2

cmake_minimum_required(VERSION 3.25)
project(Strates VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# ---- The engine ----

set(TNGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "Root of the TNgine repository")
set(ENGINE_BUILD_SANDBOX OFF CACHE BOOL "" FORCE)
set(ENGINE_BUILD_EDITOR OFF CACHE BOOL "" FORCE)
set(ENGINE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${TNGINE_ROOT}" TNgine EXCLUDE_FROM_ALL)

# The engine sets these for its own folders: the game must be compiled the same way (iterator debug
# level, configuration macros) and end up next to the engine's files.
get_directory_property(_engine_definitions DIRECTORY "${TNGINE_ROOT}" COMPILE_DEFINITIONS)
get_directory_property(_engine_options DIRECTORY "${TNGINE_ROOT}" COMPILE_OPTIONS)
set_directory_properties(PROPERTIES COMPILE_DEFINITIONS "${_engine_definitions}" COMPILE_OPTIONS "${_engine_options}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ---- StratesGame: the rules and the world. Plain C++ and GLM, no engine, so it runs in tests. ----

file(GLOB_RECURSE _game_sources CONFIGURE_DEPENDS Game/*.cpp Game/*.h)
find_package(Threads REQUIRED)
add_library(StratesGame STATIC ${_game_sources})
target_include_directories(StratesGame PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(StratesGame PUBLIC glm_headers Threads::Threads)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${_game_sources})

# ---- Strates: the executable. Lends the engine's device, window and input to the game. ----

file(GLOB _app_sources CONFIGURE_DEPENDS App/*.cpp App/*.h)
add_executable(Strates ${_app_sources})
target_link_libraries(Strates PRIVATE TNgine::Engine StratesGame glfw)
target_compile_definitions(Strates PRIVATE STRATES_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Assets")
tngine_copy_content(Strates SOURCE_DIR "${TNGINE_ROOT}/Content/Assets")
tngine_compile_shaders(Strates SOURCE_DIR "${TNGINE_ROOT}/Content/Assets/Shaders")
add_custom_command(TARGET Strates POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets" "$<TARGET_FILE_DIR:Strates>/StratesAssets"
    VERBATIM)

# ---- StratesScripts: the engine scripts that run the game, live coded like any script module. ----

tngine_add_script_module(StratesScripts HOST Strates SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Scripts")
target_link_libraries(StratesScripts PRIVATE StratesGame)

# ---- StratesTests: the rules checked without a window. ----

file(GLOB _test_sources CONFIGURE_DEPENDS Tests/*.cpp Tests/*.h)
add_executable(StratesTests ${_test_sources})
target_link_libraries(StratesTests PRIVATE StratesGame)

foreach(_target StratesGame Strates StratesTests)
    set_project_warnings(${_target})
    set_target_properties(${_target} PROPERTIES FOLDER "Strates")
endforeach()
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT Strates)
