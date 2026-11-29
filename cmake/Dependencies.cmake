include(FetchContent)

set(FETCHCONTENT_QUIET ON)
find_package(Threads REQUIRED)

# =========================================================
# GLFW (window + input, Windows/Linux/macOS)
# =========================================================

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(glfw)

# =========================================================
# SPDLOG
# =========================================================

set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.14.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(spdlog)

# =========================================================
# ENTT
# =========================================================

FetchContent_Declare(
    entt
    GIT_REPOSITORY https://github.com/skypjack/entt.git
    GIT_TAG v3.13.2
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(entt)

# =========================================================
# TINYGLTF (header only: populate without running its CMake)
# =========================================================

FetchContent_Declare(
    tinygltf
    GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
    GIT_TAG v2.9.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR _no_cmake_
)
FetchContent_MakeAvailable(tinygltf)

add_library(tinygltf INTERFACE)
target_include_directories(tinygltf SYSTEM INTERFACE ${tinygltf_SOURCE_DIR})

# =========================================================
# GLM (header only): scene math (transforms, cameras, quaternions)
# =========================================================

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR _no_cmake_
)
FetchContent_MakeAvailable(glm)

add_library(glm_headers INTERFACE)
target_include_directories(glm_headers SYSTEM INTERFACE ${glm_SOURCE_DIR})
# Engine conventions: radians, [0, 1] clip depth (Vulkan / D3D12), right-handed.
target_compile_definitions(glm_headers INTERFACE GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_FORCE_RADIANS GLM_ENABLE_EXPERIMENTAL)

# =========================================================
# nlohmann/json (header only): scene files. Release archive = headers only (small).
# =========================================================

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR _no_cmake_
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(nlohmann_json_headers INTERFACE)
target_include_directories(nlohmann_json_headers SYSTEM INTERFACE ${nlohmann_json_SOURCE_DIR}/include)

# =========================================================
# stb (header only): stb_truetype for the engine UI fonts.
# No release tags upstream: pinned to a commit for reproducible builds.
# =========================================================

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
    SOURCE_SUBDIR _no_cmake_
)
FetchContent_MakeAvailable(stb)

add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR})

# =========================================================
# Dear ImGui (docking branch). Only the core: the engine provides
# its own platform glue and an RHI-based renderer (UI module).
# =========================================================

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1-docking
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR _no_cmake_
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR})
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
set_target_properties(imgui PROPERTIES FOLDER "ThirdParty")

# =========================================================
# Vulkan headers + Vulkan Memory Allocator
# =========================================================

if(ENGINE_ENABLE_VULKAN)
    # Only headers + glslc are needed: the loader is opened at runtime.
    find_package(Vulkan REQUIRED OPTIONAL_COMPONENTS glslc)

    # VMA: use the copy shipped with the Vulkan SDK when present, else fetch it.
    find_path(VMA_INCLUDE_DIR
        NAMES vma/vk_mem_alloc.h
        HINTS ${Vulkan_INCLUDE_DIRS} "$ENV{VULKAN_SDK}/Include" "$ENV{VULKAN_SDK}/include"
        NO_CACHE
    )

    if(NOT VMA_INCLUDE_DIR)
        FetchContent_Declare(
            vma
            GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
            GIT_TAG v3.1.0
            GIT_SHALLOW TRUE
            SOURCE_SUBDIR _no_cmake_
        )
        FetchContent_MakeAvailable(vma)

        # The repository layout is include/vk_mem_alloc.h: expose it as <vma/vk_mem_alloc.h>.
        set(VMA_INCLUDE_DIR ${CMAKE_BINARY_DIR}/_generated/vma_include)
        file(MAKE_DIRECTORY ${VMA_INCLUDE_DIR}/vma)
        configure_file(${vma_SOURCE_DIR}/include/vk_mem_alloc.h ${VMA_INCLUDE_DIR}/vma/vk_mem_alloc.h COPYONLY)
    endif()

    add_library(VulkanMemoryAllocator INTERFACE)
    target_include_directories(VulkanMemoryAllocator SYSTEM INTERFACE ${VMA_INCLUDE_DIR})
    target_link_libraries(VulkanMemoryAllocator INTERFACE Vulkan::Headers)

    message(STATUS "Vulkan headers: ${Vulkan_INCLUDE_DIRS}")
    message(STATUS "glslc: ${Vulkan_GLSLC_EXECUTABLE}")
    message(STATUS "VMA: ${VMA_INCLUDE_DIR}")
endif()

# Keep third-party targets out of the way in IDEs.
foreach(_dep glfw spdlog EnTT update_mappings uninstall)
    if(TARGET ${_dep})
        get_target_property(_aliased ${_dep} ALIASED_TARGET)
        if(NOT _aliased)
            set_target_properties(${_dep} PROPERTIES FOLDER "ThirdParty")
        endif()
    endif()
endforeach()
