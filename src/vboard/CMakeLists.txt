add_library(cartucho_vboard VirtualBoard.cpp)
target_include_directories(cartucho_vboard PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cartucho_vboard PUBLIC cartucho_core)
