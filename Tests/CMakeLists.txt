# TNgine unit tests (development only).
#
#   build:  the TNgineTests target (also built and run before the Sandbox, see below)
#   run:    ctest --preset <preset>     or run bin/<Config>/TNgineTests directly
#
# Tests cover engine code that runs without a GPU or a window (containers, file system, scene,
# serialization, undo history, picking, mesh processing...). Add a file here and it is picked up.

include(FetchContent)

# doctest: single-header test framework, fetched only when the tests are enabled.
# Only the header and the CTest discovery script are used (its own CMakeLists predates CMake 4).
FetchContent_Declare(
    doctest
    URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.11.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR _no_cmake_
)
FetchContent_MakeAvailable(doctest)

add_library(tngine_doctest INTERFACE)
target_include_directories(tngine_doctest SYSTEM INTERFACE ${doctest_SOURCE_DIR})

file(GLOB_RECURSE TNGINE_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)

add_executable(TNgineTests ${TNGINE_TEST_SOURCES})
target_link_libraries(TNgineTests PRIVATE
    TNgine::Core
    TNgine::Platform
    TNgine::Render
    TNgine::Scene
    TNgine::Scripting
    tngine_script_scanner
    TNgine::Audio
    TNgine::Engine
    TNgine::UI
    stb
    tngine_doctest
)
target_include_directories(TNgineTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# Sample files of the libraries (Ogg Vorbis files that test the decoder).
target_compile_definitions(TNgineTests PRIVATE TNGINE_STB_DIR="${stb_SOURCE_DIR}")
set_target_properties(TNgineTests PROPERTIES FOLDER "Tests")
set_project_warnings(TNgineTests)

# One CTest entry per test case (ctest -R Scene, IDE test explorers).
include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(TNgineTests)

if(ENGINE_TESTS_RUN_ON_BUILD)
    # Run right after linking: the target relinks whenever a test or an engine library it uses
    # changes, so every engine edit is checked. A failing test fails the build and is printed.
    add_custom_command(TARGET TNgineTests POST_BUILD
        COMMAND $<TARGET_FILE:TNgineTests> --no-path-filenames --no-intro
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Running TNgine unit tests"
        VERBATIM
    )

    # Building the game builds (and so runs) the tests first.
    if(TARGET Sandbox)
        add_dependencies(Sandbox TNgineTests)
    endif()
endif()

# Stress tests (Tests/Stress): the engine under load. Skipped by the run above (they take a while,
# more so in Debug); build this target to run them and print their timings.
add_custom_target(TNgineStress
    COMMAND $<TARGET_FILE:TNgineTests> --no-skip --test-suite=Stress --no-path-filenames --no-intro --success=false
    DEPENDS TNgineTests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running TNgine stress tests"
    VERBATIM
)
set_target_properties(TNgineStress PROPERTIES FOLDER "Tests")
