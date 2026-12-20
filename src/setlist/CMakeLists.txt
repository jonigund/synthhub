add_library(cartucho_setlist STATIC
    Setlist.cpp
    SceneLoader.cpp
)
target_include_directories(cartucho_setlist PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cartucho_setlist PUBLIC cartucho_juce cartucho_core cartucho_audio cartucho_tracks cartucho_routing cartucho_profiles)
