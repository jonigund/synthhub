add_library(cartucho_app STATIC AppController.cpp ../live/LiveEngine.cpp MainWindow.cpp ScreenRegistry.cpp)
cartucho_ios_add_sources()
target_include_directories(cartucho_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(cartucho_app PUBLIC CARTUCHO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
if(CARTUCHO_PACKAGED_BUILD)
    target_compile_definitions(cartucho_app PRIVATE CARTUCHO_PACKAGED_BUILD=1)
endif()
target_link_libraries(cartucho_app PUBLIC cartucho_ui cartucho_juce cartucho_audio cartucho_midi
    cartucho_profiles cartucho_routing cartucho_setlist cartucho_tracks cartucho_firmware)
if(CARTUCHO_HAS_PACKS)
    target_link_libraries(cartucho_app PUBLIC cartucho_packs)
    target_compile_definitions(cartucho_app PRIVATE CARTUCHO_HAS_PACKS=1
        CARTUCHO_APP_VERSION="${PROJECT_VERSION}"
        CARTUCHO_PACK_KEY_ID="${SYNTHHUB_PACK_KEY_ID}"
        CARTUCHO_PACK_PUBLIC_KEY="${SYNTHHUB_PACK_PUBLIC_KEY}")
endif()
cartucho_ios_juce_args(CARTUCHO_APP_PLATFORM_ARGS)
if(APPLE)
    set(synthhub_icon "${PROJECT_SOURCE_DIR}/assets/brand/png/icon-macos-1024.png")
else()
    set(synthhub_icon "${PROJECT_SOURCE_DIR}/assets/brand/png/icon-1024.png")
endif()
# macOS: identificador do pacote igual ao do instalador (.pkg) e ao applicationId do Android, texto de permissão de
# Bluetooth (o macOS encerra o app que usa Bluetooth sem essa descrição) e categoria "Música" no Finder.
# Microfone fica desligado: o app só toca (o áudio abre 0 entradas).
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CARTUCHO_APP_PLATFORM_ARGS
        BUNDLE_ID "br.com.synthhub.app"
        COMPANY_NAME "Synth Hub"
        BLUETOOTH_PERMISSION_ENABLED TRUE
        BLUETOOTH_PERMISSION_TEXT "Synth Hub usa Bluetooth para conectar controladores MIDI sem fio."
        MICROPHONE_PERMISSION_ENABLED FALSE
        PLIST_TO_MERGE "<plist><dict><key>LSApplicationCategoryType</key><string>public.app-category.music</string></dict></plist>")
endif()
juce_add_gui_app(SynthHub PRODUCT_NAME "Synth Hub" ICON_BIG "${synthhub_icon}"
    ${CARTUCHO_APP_PLATFORM_ARGS})
target_sources(SynthHub PRIVATE Main.cpp)
target_link_libraries(SynthHub PRIVATE cartucho_app juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(UNIX AND NOT APPLE)
    install(TARGETS SynthHub RUNTIME DESTINATION bin)
    foreach(icon_size 16 24 32 48 64 128 256 512)
        install(FILES "${PROJECT_SOURCE_DIR}/assets/brand/png/icon-${icon_size}.png"
            DESTINATION "share/icons/hicolor/${icon_size}x${icon_size}/apps" RENAME synth-hub.png)
    endforeach()
endif()
