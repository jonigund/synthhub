add_executable(render_demo render_demo.cpp)
target_include_directories(render_demo PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(render_demo PRIVATE cartucho_firmware cartucho_vboard cartucho_core cartucho_juce)

add_executable(render_sf2_demo render_sf2_demo.cpp)
target_link_libraries(render_sf2_demo PRIVATE cartucho_sf2 cartucho_juce)

if(UNIX AND NOT APPLE)
    target_link_libraries(render_demo PRIVATE dl pthread)
endif()

add_executable(chain_probe chain_probe.cpp)
target_include_directories(chain_probe PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(chain_probe PRIVATE cartucho_tracks cartucho_audio cartucho_firmware cartucho_juce)
if(UNIX AND NOT APPLE)
    target_link_libraries(chain_probe PRIVATE dl pthread)
endif()

if(TARGET cartucho_packs)
    add_executable(shfw shfw/main.cpp)
    target_include_directories(shfw PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(shfw PRIVATE cartucho_packs)
endif()
