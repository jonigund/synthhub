add_library(cartucho_midi STATIC MidiHub.cpp)
target_include_directories(cartucho_midi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cartucho_midi PUBLIC cartucho_juce)
