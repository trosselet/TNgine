# Game executable (scripts excluded: they are built as a hot-reloadable module below).
file(GLOB SANDBOX_SOURCES CONFIGURE_DEPENDS *.cpp *.h)

add_executable(Sandbox ${SANDBOX_SOURCES})
target_link_libraries(Sandbox PRIVATE TNgine::Engine)
set_project_warnings(Sandbox)

set_target_properties(Sandbox PROPERTIES
    OUTPUT_NAME "TNgine"
    FOLDER "Applications"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:Sandbox>"
)

set(CONTENT_DIR "${PROJECT_SOURCE_DIR}/Content/Assets")

tngine_copy_content(Sandbox SOURCE_DIR "${CONTENT_DIR}")
tngine_compile_shaders(Sandbox SOURCE_DIR "${CONTENT_DIR}/Shaders")

set_property(DIRECTORY ${PROJECT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT Sandbox)

# C++ gameplay scripts: Sandbox/Scripts -> SandboxScripts shared library (live coding).
tngine_add_script_module(SandboxScripts HOST Sandbox SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Scripts")
