add_library(cartucho_sf2 STATIC Sf2Library.cpp Sf2Synth.cpp Sf2PlaybackEngine.cpp)
target_include_directories(cartucho_sf2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cartucho_sf2 PUBLIC cartucho_juce cartucho_dsp)
target_sources(cartucho_sf2 PRIVATE Sf2LibraryStore.cpp)
