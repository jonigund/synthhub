# Código de iOS/iPadOS (F10.1). Este diretório só é adicionado pelo cmake/Ios.cmake, em build iOS.
add_library(cartucho_app_ios STATIC IosAudioSession.mm IosMidiPairing.cpp)
target_include_directories(cartucho_app_ios PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cartucho_app_ios PUBLIC cartucho_juce)
target_link_libraries(cartucho_app_ios PRIVATE "-framework AVFoundation" "-framework Foundation")
