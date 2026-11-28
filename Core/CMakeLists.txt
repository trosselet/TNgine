tngine_add_module(Core
    PUBLIC_DEPS
        spdlog::spdlog
        Threads::Threads
        ${CMAKE_DL_LIBS}
)
