# TNgineHeaderTool: finds the fields scripts show in the editor (public variables, TNGINE_FIELD).
# Run by tngine_add_script_module() before each build of a script module (see cmake/Scripts.cmake).

add_library(tngine_script_scanner STATIC
    ScriptFieldScanner.cpp
    ScriptFieldScanner.h
)
target_include_directories(tngine_script_scanner PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(tngine_script_scanner PUBLIC cxx_std_20)
set_project_warnings(tngine_script_scanner)

add_executable(TNgineHeaderTool main.cpp)
target_link_libraries(TNgineHeaderTool PRIVATE tngine_script_scanner)
set_project_warnings(TNgineHeaderTool)

set_target_properties(tngine_script_scanner TNgineHeaderTool PROPERTIES FOLDER "Tools")
