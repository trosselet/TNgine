cmake_minimum_required(VERSION 3.25)

project(TNgine
    VERSION 0.1.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Engine static libraries are also linked into hot-reloadable script modules (shared libraries).
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# =========================================================
# Output directories (multi-config generators append /<Config>)
# =========================================================

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# =========================================================
# Modules
# =========================================================

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(Options)
include(CompilerWarnings)
include(Dependencies)
include(TNgineModule)
include(Shaders)
include(Scripts)

# =========================================================
# Engine modules (dependency order)
# =========================================================

add_subdirectory(Core)
add_subdirectory(Platform)
add_subdirectory(RHI)
add_subdirectory(Assets)
add_subdirectory(Scene)
add_subdirectory(Render)
add_subdirectory(UI)
add_subdirectory(ScriptAPI)
add_subdirectory(Scripting)
add_subdirectory(Audio)
add_subdirectory(Tools/ScriptHeaderTool)

# =========================================================
# Graphics backends (several can be compiled in; chosen at runtime)
# =========================================================

if(ENGINE_ENABLE_VULKAN)
    add_subdirectory(Backends/Vulkan)
endif()

foreach(_backend OpenGL D3D12)
    string(TOUPPER ${_backend} _upper)
    if(ENGINE_ENABLE_${_upper})
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Backends/${_backend}/CMakeLists.txt")
            add_subdirectory(Backends/${_backend})
        else()
            message(FATAL_ERROR "ENGINE_ENABLE_${_upper}=ON but Backends/${_backend} is not implemented yet (see Backends/README.md)")
        endif()
    endif()
endforeach()

add_subdirectory(Engine)
add_subdirectory(Editor)

if(ENGINE_BUILD_SANDBOX)
    add_subdirectory(Sandbox)
endif()

if(ENGINE_BUILD_EDITOR)
    add_subdirectory(EditorApp)
    add_subdirectory(Player)   # what the editor's "Build game" ships
endif()

# =========================================================
# Unit tests (development only: see cmake/Options.cmake)
# =========================================================

if(ENGINE_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(Tests)
endif()
