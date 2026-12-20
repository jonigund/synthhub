juce_add_binary_data(cartucho_fonts SOURCES
    "${PROJECT_SOURCE_DIR}/assets/fonts/SpaceGrotesk-500.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/SpaceGrotesk-700.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/Inter-400.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/Inter-500.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/Inter-600.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/JetBrainsMono-500.ttf"
    "${PROJECT_SOURCE_DIR}/assets/fonts/JetBrainsMono-600.ttf")

juce_add_binary_data(synthhub_brand NAMESPACE BrandData HEADER_NAME BrandData.h SOURCES
    "${PROJECT_SOURCE_DIR}/assets/brand/png/mark-256.png"
    "${PROJECT_SOURCE_DIR}/assets/brand/png/icon-256.png")

add_library(cartucho_ui STATIC Theme.cpp FirmwareMetadata.cpp Brand.cpp CartuchoLookAndFeel.cpp AboutScreen.cpp IntroAnimation.cpp)
target_sources(cartucho_ui PRIVATE design/Tokens.cpp)
target_sources(cartucho_ui PRIVATE design/Controls.cpp)
target_sources(cartucho_ui PRIVATE design/StageComponents.cpp)
target_sources(cartucho_ui PRIVATE design/DesignGallery.cpp)
target_sources(cartucho_ui PRIVATE design/FirmwarePadGrid.cpp)
target_sources(cartucho_ui PRIVATE design/ConfirmDialog.cpp)
target_include_directories(cartucho_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
target_include_directories(cartucho_ui PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_sources(cartucho_ui PRIVATE FirmwareScreen.cpp)
target_sources(cartucho_ui PRIVATE ConnectScreen.cpp MapScreen.cpp VelocityCurvePanel.cpp SoundBrowser.cpp)
target_sources(cartucho_ui PRIVATE Layout.cpp LearnableControl.cpp)
target_sources(cartucho_ui PRIVATE SettingsScreens.cpp)
target_sources(cartucho_ui PRIVATE Sf2LibrarySettingsScreen.cpp FirmwarePacksScreen.cpp)
target_link_libraries(cartucho_ui PUBLIC cartucho_juce cartucho_midi cartucho_sf2 PRIVATE cartucho_fonts synthhub_brand)

# [F2.6] Display do firmware
target_sources(cartucho_ui PRIVATE FirmwareDisplay.cpp)
target_sources(cartucho_ui PRIVATE LiveScreen.cpp LiveStoreDialog.cpp)
