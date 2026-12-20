add_library(cartucho_tracks STATIC
    FirmwareTrack.cpp
)
target_include_directories(cartucho_tracks PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cartucho_tracks PUBLIC cartucho_juce cartucho_core cartucho_firmware cartucho_profiles cartucho_audio)
target_compile_definitions(cartucho_tracks PUBLIC CARTUCHO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
