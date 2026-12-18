# Audio: WAV and Ogg Vorbis clips (long ones streamed), a software mixer (volume, pitch, looping, 3D attenuation and panning) and the
# platform output (WASAPI on Windows; silent elsewhere for now). No external library.
set(_audio_private_deps)
if(WIN32)
    list(APPEND _audio_private_deps ole32)
endif()

tngine_add_module(Audio
    PUBLIC_DEPS
        TNgine::Core
        TNgine::Platform
        glm_headers
    PRIVATE_DEPS
        stb
        ${_audio_private_deps}
)
