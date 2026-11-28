# Warning and code generation flags applied to engine targets (not third-party code).

function(set_project_warnings target)
    get_target_property(_type ${target} TYPE)
    if(_type STREQUAL "INTERFACE_LIBRARY")
        return()
    endif()

    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W3
            /permissive-        # standard conformance
            /utf-8              # source and execution charset
            /Zc:__cplusplus     # correct __cplusplus value
            /Zc:preprocessor    # standard preprocessor (__VA_OPT__)
            /MP                 # parallel compilation
        )
        if(ENGINE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wno-unused-parameter
            -Wno-missing-field-initializers
        )
        if(ENGINE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
