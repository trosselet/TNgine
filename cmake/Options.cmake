# =========================================================
# Global Build Options
# =========================================================

option(ENGINE_BUILD_SANDBOX "Build the Sandbox example application" ON)
option(ENGINE_BUILD_EDITOR "Build the standalone editor (TNgineEditor)" ON)
# Unit tests are a development tool: built only when TNgine is the top-level project (not when a
# game pulls it in with add_subdirectory / FetchContent) and when the Tests/ folder is present
# (it is left out of source archives, see .gitattributes). Never installed or shipped.
if(PROJECT_IS_TOP_LEVEL AND EXISTS "${PROJECT_SOURCE_DIR}/Tests/CMakeLists.txt")
    set(_tngine_tests_default ON)
else()
    set(_tngine_tests_default OFF)
endif()
option(ENGINE_BUILD_TESTS "Build the engine unit tests (development only)" ${_tngine_tests_default})
option(ENGINE_TESTS_RUN_ON_BUILD "Run the unit tests after every build that changes them or the engine; a failure fails the build" ON)

# =========================================================
# Rendering Backends
# =========================================================

option(ENGINE_ENABLE_VULKAN "Enable Vulkan backend (Windows, Linux, macOS via MoltenVK)" ON)
option(ENGINE_ENABLE_OPENGL "Enable OpenGL backend" OFF)
option(ENGINE_ENABLE_D3D12 "Enable Direct3D 12 backend (Windows)" OFF)

if(ENGINE_ENABLE_D3D12 AND NOT WIN32)
    message(WARNING "Direct3D 12 is only available on Windows: disabling it")
    set(ENGINE_ENABLE_D3D12 OFF CACHE BOOL "" FORCE)
endif()

# =========================================================
# Features
# =========================================================

option(ENGINE_ENABLE_HOT_RELOAD "Watch Content/ and hot reload shaders at runtime" ON)
option(ENGINE_ENABLE_PROFILING "Enable profiling instrumentation" ON)
option(ENGINE_ENABLE_LOGGING "Enable logging system" ON)
option(ENGINE_ENABLE_ASSERTS_IN_RELEASE "Keep asserts in optimized builds" OFF)

# =========================================================
# Compiler Features
# =========================================================

option(ENGINE_ENABLE_LTO "Enable link time optimization for optimized configs" OFF)
option(ENGINE_ENABLE_PCH "Enable precompiled headers" ON)
option(ENGINE_ENABLE_ASAN "Enable AddressSanitizer" OFF)
# Debug builds: the engine's hot modules compiled optimized (like Unreal's DebugGame), so scenes run
# at full speed while the editor, the engine glue and game scripts stay fully debuggable.
option(ENGINE_OPTIMIZE_DEBUG "Optimize the engine's hot modules in Debug builds" ON)
set(ENGINE_OPTIMIZED_DEBUG_MODULES "Core;Platform;RHI;VulkanBackend;Render;Scene;UI;Audio;Assets" CACHE STRING
    "Modules compiled optimized in Debug when ENGINE_OPTIMIZE_DEBUG is ON")
option(ENGINE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# =========================================================
# Platform defines (Core/define.h also detects these)
# =========================================================

if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

# =========================================================
# Configuration defines (generator expressions: work with
# multi-config generators like Visual Studio and Xcode)
# =========================================================

add_compile_definitions(
    $<$<CONFIG:Debug>:TNGINE_DEBUG>
    $<$<CONFIG:Release>:TNGINE_RELEASE>
    $<$<CONFIG:RelWithDebInfo>:TNGINE_RELWITHDEBINFO>
    $<$<CONFIG:Debug>:TNGINE_ENABLE_ASSERTS>
)

if(ENGINE_ENABLE_ASSERTS_IN_RELEASE)
    add_compile_definitions(TNGINE_ENABLE_ASSERTS)
endif()

if(NOT ENGINE_ENABLE_LOGGING)
    add_compile_definitions(TNGINE_DISABLE_LOGGING)
endif()

if(ENGINE_ENABLE_PROFILING)
    add_compile_definitions($<$<NOT:$<CONFIG:Release>>:TNGINE_ENABLE_PROFILING>)
endif()

# =========================================================
# LTO
# =========================================================

if(ENGINE_ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _ipo_supported OUTPUT _ipo_error)
    if(_ipo_supported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO ON)
    else()
        message(WARNING "LTO not supported: ${_ipo_error}")
    endif()
endif()

# =========================================================
# AddressSanitizer
# =========================================================

if(ENGINE_ENABLE_ASAN)
    if(MSVC)
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/INCREMENTAL:NO)
        string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
        string(REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    else()
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
    message(STATUS "AddressSanitizer enabled")
endif()

# =========================================================
# Optimized engine modules in Debug
# =========================================================

if(MSVC)
    # Incremental linking fails at random with big static libraries ("LNK1235: corrupt or invalid
    # COFF symbol table", on a library that is fine) with the 14.5x linker. A full link takes about
    # a second here.
    foreach(_kind EXE SHARED MODULE)
        foreach(_config DEBUG RELWITHDEBINFO)
            string(REGEX REPLACE "/INCREMENTAL(:[A-Z]+)?" "" CMAKE_${_kind}_LINKER_FLAGS_${_config} "${CMAKE_${_kind}_LINKER_FLAGS_${_config}}")
            string(APPEND CMAKE_${_kind}_LINKER_FLAGS_${_config} " /INCREMENTAL:NO")
        endforeach()
    endforeach()
    # Big files (the editor's inspector) have more sections than an object file holds by default.
    add_compile_options(/bigobj)
endif()

if(ENGINE_OPTIMIZE_DEBUG AND MSVC)
    # The global Debug flags lose /Od /Ob0 /RTC1 (cl does not optimize without /O anyway, and the
    # run-time checks cannot be mixed with /O2); tngine_add_module puts back /Od on the other modules.
    foreach(_flags CMAKE_CXX_FLAGS_DEBUG CMAKE_C_FLAGS_DEBUG)
        string(REPLACE "/RTC1" "" ${_flags} "${${_flags}}")
        string(REPLACE "/Od" "" ${_flags} "${${_flags}}")
        string(REPLACE "/Ob0" "" ${_flags} "${${_flags}}")
    endforeach()
    # The debug standard library keeps its bounds checks but not its iterator tracking (level 2 makes
    # every container operation many times slower). It must be the same in every library, so it is
    # set for the whole build, third-party code included.
    add_compile_definitions($<$<CONFIG:Debug>:_ITERATOR_DEBUG_LEVEL=1>)
endif()
