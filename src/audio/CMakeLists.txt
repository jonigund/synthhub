add_library(cartucho_audio STATIC
    AudioEngine.cpp
    Mixer.cpp
    Resampler.cpp
)
target_include_directories(cartucho_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cartucho_audio PUBLIC cartucho_juce cartucho_core cartucho_dsp)
