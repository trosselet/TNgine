# tngine_compile_shaders(<target> SOURCE_DIR <dir>)
#
# Compiles every GLSL stage under SOURCE_DIR to SPIR-V at build time and copies the
# result next to the executable (Assets/Shaders/<name>.spv). The engine compiles
# shaders at runtime when glslc is available (hot reload); these files are the
# fallback for machines without the SDK and catch shader errors at build time.

function(tngine_compile_shaders TARGET)
    cmake_parse_arguments(ARG "" "SOURCE_DIR" "" ${ARGN})

    if(NOT Vulkan_GLSLC_EXECUTABLE)
        message(WARNING "glslc not found: shaders will not be precompiled for ${TARGET}")
        return()
    endif()

    file(GLOB_RECURSE _shaders CONFIGURE_DEPENDS
        "${ARG_SOURCE_DIR}/*.vert" "${ARG_SOURCE_DIR}/*.frag" "${ARG_SOURCE_DIR}/*.comp"
        "${ARG_SOURCE_DIR}/*.geom" "${ARG_SOURCE_DIR}/*.tesc" "${ARG_SOURCE_DIR}/*.tese"
    )

    set(_out_dir "${CMAKE_BINARY_DIR}/ShaderBin/${TARGET}")
    set(_outputs)

    foreach(_shader ${_shaders})
        file(RELATIVE_PATH _rel ${ARG_SOURCE_DIR} ${_shader})
        set(_spv "${_out_dir}/${_rel}.spv")
        get_filename_component(_spv_dir ${_spv} DIRECTORY)

        add_custom_command(
            OUTPUT ${_spv}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${_spv_dir}
            COMMAND ${Vulkan_GLSLC_EXECUTABLE} --target-env=vulkan1.2 -O
                    -I ${ARG_SOURCE_DIR}
                    -MD -MF ${_spv}.d
                    -o ${_spv} ${_shader}
            DEPENDS ${_shader}
            DEPFILE ${_spv}.d
            COMMENT "GLSL -> SPIR-V ${_rel}"
            VERBATIM
        )
        list(APPEND _outputs ${_spv})
    endforeach()

    add_custom_target(${TARGET}_Shaders DEPENDS ${_outputs} SOURCES ${_shaders})
    set_target_properties(${TARGET}_Shaders PROPERTIES FOLDER "Shaders")
    add_dependencies(${TARGET} ${TARGET}_Shaders)

    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${TARGET}>/Assets/Shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${_out_dir}" "$<TARGET_FILE_DIR:${TARGET}>/Assets/Shaders"
        VERBATIM
    )
endfunction()

# tngine_copy_content(<target> SOURCE_DIR <dir>)
# Copies runtime content next to the executable (for running outside the repo).
# One shared target, run on every build: an edited scene or texture reaches bin/Assets even
# when no executable relinks (a POST_BUILD copy missed those).
function(tngine_copy_content TARGET)
    cmake_parse_arguments(ARG "" "SOURCE_DIR" "" ${ARGN})

    if(NOT TARGET TNgine_Content)
        get_property(_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
        set(_bin "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
        if(_multi)
            set(_bin "${_bin}/$<CONFIG>")
        endif()
        if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
            set(_copy copy_directory_if_different)
        else()
            set(_copy copy_directory)
        endif()
        add_custom_target(TNgine_Content
            COMMAND ${CMAKE_COMMAND} -E ${_copy} "${ARG_SOURCE_DIR}" "${_bin}/Assets"
            COMMENT "Copying content"
            VERBATIM
        )
        set_target_properties(TNgine_Content PROPERTIES FOLDER "Content")
    endif()
    add_dependencies(${TARGET} TNgine_Content)
endfunction()
