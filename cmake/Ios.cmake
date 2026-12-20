# Configuração iOS e iPadOS do Cartucho. Sem efeito fora de CMAKE_SYSTEM_NAME=iOS.
#
# Uso no CMake raiz:
#   include(cmake/Ios.cmake)
#   cartucho_ios_juce_args(CARTUCHO_APP_PLATFORM_ARGS)
#   juce_add_gui_app(SynthHub PRODUCT_NAME "Synth Hub" ${CARTUCHO_APP_PLATFORM_ARGS})
#   cartucho_ios_add_sources()          # depois de criar cartucho_app
#
# Os argumentos precisam ir para juce_add_gui_app: o JUCE grava o Info.plist no configure, dentro dessa
# chamada (third_party/JUCE/extras/Build/CMake/JUCEUtils.cmake, _juce_initialise_target e
# _juce_write_configure_time_info). Definir as propriedades depois não tem efeito.
#
# Chaves geradas e de onde vêm (third_party/JUCE/extras/Build/juce_build_tools/utils/juce_PlistOptions.cpp):
#   NSBluetoothAlwaysUsageDescription, NSBluetoothPeripheralUsageDescription  <- BLUETOOTH_PERMISSION_*
#   UIFileSharingEnabled                                                       <- FILE_SHARING_ENABLED
#   UIBackgroundModes: "audio"                                                 <- BACKGROUND_AUDIO_ENABLED
#   UIBackgroundModes: "bluetooth-central"                                     <- BACKGROUND_BLE_ENABLED

set(CARTUCHO_IOS_BUNDLE_ID "a definir" CACHE STRING "Bundle ID do app no iOS (App Store Connect)")

function(cartucho_ios_juce_args out_var)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(${out_var} "" PARENT_SCOPE)
        return()
    endif()

    if(CARTUCHO_IOS_BUNDLE_ID STREQUAL "a definir")
        message(WARNING "CARTUCHO_IOS_BUNDLE_ID não definido: o build iOS não sobe para o TestFlight.")
    endif()

    # Permissões: Bluetooth para o pareamento de controladores MIDI sem fio. Microfone e câmera ficam desligados
    # (o app não captura áudio nem vídeo).
    # Modos de fundo: só "audio", para o som continuar com a tela bloqueada. BLE em segundo plano fica desligado
    # até haver necessidade comprovada.
    # Arquivos: UIFileSharingEnabled deixa o app aparecer no app Arquivos, para importar SF2 e pacotes.
    set(args
        BUNDLE_ID "${CARTUCHO_IOS_BUNDLE_ID}"
        BLUETOOTH_PERMISSION_ENABLED TRUE
        BLUETOOTH_PERMISSION_TEXT "Synth Hub usa Bluetooth para conectar controladores MIDI sem fio."
        FILE_SHARING_ENABLED TRUE
        BACKGROUND_AUDIO_ENABLED TRUE
        BACKGROUND_BLE_ENABLED FALSE
        MICROPHONE_PERMISSION_ENABLED FALSE)
    set(${out_var} "${args}" PARENT_SCOPE)
endfunction()

# Liga o código específico de iOS (src/app/ios) ao app. Só existe no build iOS.
function(cartucho_ios_add_sources)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        return()
    endif()
    add_subdirectory("${PROJECT_SOURCE_DIR}/src/app/ios" "${CMAKE_BINARY_DIR}/src/app/ios")
    if(TARGET cartucho_app)
        target_link_libraries(cartucho_app PUBLIC cartucho_app_ios)
    endif()
endfunction()
