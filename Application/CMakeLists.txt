file(GLOB_RECURSE APP_SOURCES
    CONFIGURE_DEPENDS
    *.cpp
    *.h
)

add_executable(Application ${APP_SOURCES})

set_target_properties(Application
PROPERTIES
    OUTPUT_NAME "TNgine"
)

target_include_directories(Application
PUBLIC
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Application
PRIVATE
    TNgine::Core
    TNgine::Platform
    TNgine::RHI
    TNgine::Assets
    TNgine::Scene
    TNgine::Render
)

if(ENGINE_ENABLE_VULKAN)
    target_link_libraries(Application
    PRIVATE
        TNgine::VulkanBackend
    )
endif()
if(ENGINE_ENABLE_OPENGL)
    target_link_libraries(Application
    PRIVATE
        TNgine::OpenGLBackend
    )
endif()

if(ENGINE_ENABLE_D3D12)
    target_link_libraries(Application
    PRIVATE
        TNgine::D3D12Backend
    )
endif()

# =========================================================
# Shaders
# =========================================================

find_program(GLSLC
    NAMES glslc
    HINTS "$ENV{VULKAN_SDK}/Bin"
)

if(NOT GLSLC)
    message(FATAL_ERROR "glslc not found")
endif()

set(SHADER_SOURCE_DIR "${CMAKE_SOURCE_DIR}/Content/Assets/Shaders")
set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/Shaders")

file(GLOB_RECURSE SHADERS
    CONFIGURE_DEPENDS
    "${SHADER_SOURCE_DIR}/*.vert"
    "${SHADER_SOURCE_DIR}/*.frag"
    "${SHADER_SOURCE_DIR}/*.comp"
    "${SHADER_SOURCE_DIR}/*.geom"
)

set(COMPILED_SHADERS)

foreach(SHADER ${SHADERS})

    file(RELATIVE_PATH REL_PATH ${SHADER_SOURCE_DIR} ${SHADER})

set(SPV "${SHADER}.spv")

add_custom_command(
    OUTPUT ${SPV}

    COMMAND ${GLSLC}
        ${SHADER}
        -o ${SPV}

    DEPENDS ${SHADER}

    COMMENT "Compiling shader ${REL_PATH}"
)

list(APPEND COMPILED_SHADERS ${SPV})

endforeach()

add_custom_target(Shaders ALL
    DEPENDS ${COMPILED_SHADERS}
)

add_dependencies(Application Shaders)

add_custom_command(TARGET Application POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${SHADER_OUTPUT_DIR}
        $<TARGET_FILE_DIR:Application>/Assets/Shaders
)

# =========================================================
# Assets
# =========================================================

set(ASSETS_SOURCE_DIR "${CMAKE_SOURCE_DIR}/Content/Assets")
set(ASSETS_OUTPUT_DIR "$<TARGET_FILE_DIR:Application>/Assets")

add_custom_command(TARGET Application POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${ASSETS_SOURCE_DIR}"
            "${ASSETS_OUTPUT_DIR}"
    COMMENT "Copying assets..."
)

set_project_warnings(Application)