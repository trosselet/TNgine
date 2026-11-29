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

    if(MSVC AND CMAKE_GENERATOR MATCHES "Visual Studio")
        # A debugger keeps the loaded module's PDB open: give every build its own PDB
        # name (evaluated by MSBuild at build time) so hot reload works while debugging.
        target_link_options(${TARGET} PRIVATE "/PDB:$(OutDir)$(TargetName)-$([System.DateTime]::Now.Ticks).pdb")
    endif()

    # The game builds its scripts, and knows how to rebuild them at runtime.
    add_dependencies(${ARG_HOST} ${TARGET})
    target_compile_definitions(${ARG_HOST} PRIVATE
        TNGINE_SCRIPT_MODULE_NAME="${TARGET}"
        TNGINE_SCRIPT_SOURCE_DIR="${ARG_SOURCE_DIR}"
        TNGINE_CMAKE_COMMAND="${CMAKE_COMMAND}"
        TNGINE_BUILD_DIR="${CMAKE_BINARY_DIR}"
        TNGINE_BUILD_CONFIG="$<CONFIG>"
    )
endfunction()
