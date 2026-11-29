# tngine_add_script_module(<target> HOST <game executable> SOURCE_DIR <dir>)
#
# Builds the game's C++ scripts (every .cpp under SOURCE_DIR) as a shared library next
# to the executable. The engine loads it at runtime and, in development builds, rebuilds
# and hot reloads it when a script source changes (live coding).

function(tngine_add_script_module TARGET)
    cmake_parse_arguments(ARG "" "HOST;SOURCE_DIR" "" ${ARGN})

    file(GLOB_RECURSE _sources CONFIGURE_DEPENDS
        ${ARG_SOURCE_DIR}/*.cpp
        ${ARG_SOURCE_DIR}/*.h
        ${ARG_SOURCE_DIR}/*.hpp
    )

    add_library(${TARGET} SHARED ${_sources})
    target_link_libraries(${TARGET} PRIVATE TNgine::ScriptAPI)
    set_project_warnings(${TARGET})

    set_target_properties(${TARGET} PROPERTIES
        FOLDER "Scripts"
        # Only the TNGINE_SCRIPT_MODULE() entry points are exported.
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    source_group(TREE ${ARG_SOURCE_DIR} FILES ${_sources})

    # Ninja / Makefiles + MSVC only work inside a Visual Studio developer environment
    # (INCLUDE, LIB, ...). The game rebuilds its scripts from its own process, which may not
    # have it: record the configure-time environment so the engine can restore it.
    set(_build_env_file "")
    if(MSVC AND NOT CMAKE_GENERATOR MATCHES "Visual Studio")
        set(_build_env_file "${CMAKE_BINARY_DIR}/ScriptBuildEnvironment.txt")
        set(_env_content "")
        foreach(_var INCLUDE LIB LIBPATH PATH)
            if(DEFINED ENV{${_var}})
                string(APPEND _env_content "${_var}=$ENV{${_var}}\n")
            endif()
        endforeach()
        file(WRITE "${_build_env_file}" "${_env_content}")
    endif()

    # The game builds its scripts, and knows how to rebuild them at runtime.
    add_dependencies(${ARG_HOST} ${TARGET})
    target_compile_definitions(${ARG_HOST} PRIVATE
        TNGINE_SCRIPT_MODULE_NAME="${TARGET}"
        TNGINE_SCRIPT_SOURCE_DIR="${ARG_SOURCE_DIR}"
        TNGINE_CMAKE_COMMAND="${CMAKE_COMMAND}"
        TNGINE_BUILD_DIR="${CMAKE_BINARY_DIR}"
        TNGINE_BUILD_CONFIG="$<CONFIG>"
        TNGINE_SCRIPT_BUILD_ENV="${_build_env_file}"
    )
endfunction()
