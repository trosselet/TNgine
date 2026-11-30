# tngine_add_script_module(<target> HOST <game executable> SOURCE_DIR <dir>)
#
# Builds the game's C++ scripts (every .cpp under SOURCE_DIR) as a shared library next
# to the executable. The engine loads it at runtime and, in development builds, rebuilds
# and hot reloads it when a script source changes (live coding).
#
# Before each build, TNgineHeaderTool reads the sources and writes the fields every script
# shows in the editor (public variables, TNGINE_FIELD ones) to a header force-included in
# the module's files (see Tools/ScriptHeaderTool).
#
# tngine_use_script_module(<executable> <module target> SOURCE_DIR <dir>)
#
# Another executable (the standalone editor) that loads and live-codes the same module.

function(tngine_add_script_module TARGET)
    cmake_parse_arguments(ARG "" "HOST;SOURCE_DIR" "" ${ARGN})

    file(GLOB_RECURSE _sources CONFIGURE_DEPENDS
        ${ARG_SOURCE_DIR}/*.cpp
        ${ARG_SOURCE_DIR}/*.h
        ${ARG_SOURCE_DIR}/*.hpp
    )

    # Script fields, generated from the sources. Runs on every build (a few milliseconds): file
    # dates can lie (a file restored with its old date), and the header is only rewritten when
    # its content changes, so nothing recompiles needlessly.
    set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}_generated")
    set(_gen_header "${_gen_dir}/ScriptFields.generated.h")
    set(_gen_stamp "${_gen_dir}/ScriptFields.stamp")
    add_custom_target(${TARGET}Fields
        COMMAND TNgineHeaderTool "${ARG_SOURCE_DIR}" "${_gen_header}" "${_gen_stamp}"
        BYPRODUCTS "${_gen_header}"
        COMMENT "Scanning ${TARGET} script fields"
        VERBATIM
    )
    set_target_properties(${TARGET}Fields PROPERTIES FOLDER "Scripts")

    add_library(${TARGET} SHARED ${_sources})
    add_dependencies(${TARGET} ${TARGET}Fields)
    target_link_libraries(${TARGET} PRIVATE TNgine::ScriptAPI)
    if(MSVC)
        target_compile_options(${TARGET} PRIVATE "/FI${_gen_header}")
    else()
        target_compile_options(${TARGET} PRIVATE -include "${_gen_header}")
    endif()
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

    set_target_properties(${TARGET} PROPERTIES TNGINE_SCRIPT_BUILD_ENV "${_build_env_file}")

    # The game builds its scripts, and knows how to rebuild them at runtime.
    tngine_use_script_module(${ARG_HOST} ${TARGET} SOURCE_DIR "${ARG_SOURCE_DIR}")
endfunction()

function(tngine_use_script_module HOST MODULE)
    cmake_parse_arguments(ARG "" "SOURCE_DIR" "" ${ARGN})
    get_target_property(_build_env_file ${MODULE} TNGINE_SCRIPT_BUILD_ENV)
    if(NOT _build_env_file)
        set(_build_env_file "")
    endif()

    add_dependencies(${HOST} ${MODULE})
    target_compile_definitions(${HOST} PRIVATE
        TNGINE_SCRIPT_MODULE_NAME="${MODULE}"
        TNGINE_SCRIPT_SOURCE_DIR="${ARG_SOURCE_DIR}"
        TNGINE_CMAKE_COMMAND="${CMAKE_COMMAND}"
        TNGINE_BUILD_DIR="${CMAKE_BINARY_DIR}"
        TNGINE_BUILD_CONFIG="$<CONFIG>"
        TNGINE_SCRIPT_BUILD_ENV="${_build_env_file}"
    )
endfunction()
