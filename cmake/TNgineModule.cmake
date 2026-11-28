# tngine_add_module(<Name>
#     [PUBLIC_DEPS  <targets...>]
#     [PRIVATE_DEPS <targets...>]
#     [PUBLIC_DEFINES  <defs...>]
#     [PRIVATE_DEFINES <defs...>])
#
# Creates TNgine::<Name> from every .h/.hpp/.cpp under the current directory.
# A module without .cpp files becomes an INTERFACE (header-only) library.
# Consumers include headers as <Name/...> (the repository root is on the include path).

function(tngine_add_module NAME)
    cmake_parse_arguments(ARG "" "" "PUBLIC_DEPS;PRIVATE_DEPS;PUBLIC_DEFINES;PRIVATE_DEFINES" ${ARGN})

    file(GLOB_RECURSE _headers CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/*.h
        ${CMAKE_CURRENT_SOURCE_DIR}/*.hpp
        ${CMAKE_CURRENT_SOURCE_DIR}/*.natvis
    )
    file(GLOB_RECURSE _sources CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    )

    if(_sources)
        add_library(${NAME} STATIC ${_sources} ${_headers})

        target_include_directories(${NAME}
            PUBLIC  ${PROJECT_SOURCE_DIR}
            PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        )
        target_link_libraries(${NAME}
            PUBLIC  ${ARG_PUBLIC_DEPS}
            PRIVATE ${ARG_PRIVATE_DEPS}
        )
        target_compile_definitions(${NAME}
            PUBLIC  ${ARG_PUBLIC_DEFINES}
            PRIVATE ${ARG_PRIVATE_DEFINES}
        )

        if(ENGINE_ENABLE_PCH)
            target_precompile_headers(${NAME} PRIVATE
                <algorithm> <functional> <memory> <string> <vector> <unordered_map>
            )
        endif()

        set_project_warnings(${NAME})
    else()
        add_library(${NAME} INTERFACE ${_headers})
        target_include_directories(${NAME} INTERFACE ${PROJECT_SOURCE_DIR})
        target_link_libraries(${NAME} INTERFACE ${ARG_PUBLIC_DEPS} ${ARG_PRIVATE_DEPS})
        target_compile_definitions(${NAME} INTERFACE ${ARG_PUBLIC_DEFINES} ${ARG_PRIVATE_DEFINES})
    endif()

    add_library(TNgine::${NAME} ALIAS ${NAME})
    set_target_properties(${NAME} PROPERTIES FOLDER "Engine")
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${_sources} ${_headers})
endfunction()
