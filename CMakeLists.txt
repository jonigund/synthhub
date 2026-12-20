cmake_minimum_required(VERSION 3.22)
project(Cartucho VERSION 0.4.0 LANGUAGES C CXX)
option(CARTUCHO_PACKAGED_BUILD "Disable source-tree asset fallback in distributable builds" OFF)
option(SYNTHHUB_INCLUDE_NONCOMMERCIAL "Include SMKTRON and FMEL-1 (non-commercial samples) in test builds" OFF)
option(SYNTHHUB_ENABLE_TSAN "Compile the complete application and tests with ThreadSanitizer" OFF)
option(CARTUCHO_BUILD_TOOLS "Build developer tools" ON)
if(SYNTHHUB_ENABLE_TSAN)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "SYNTHHUB_ENABLE_TSAN requires Clang or GCC")
    endif()
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=thread)
    if(UNIX AND NOT APPLE)
        # GCC TSan can fail before main when PIE is mapped into its shadow range.
        add_link_options(-no-pie)
    endif()
endif()
if(SYNTHHUB_INCLUDE_NONCOMMERCIAL)
    add_compile_definitions(SYNTHHUB_INCLUDE_NONCOMMERCIAL=1)
endif()

include(${PROJECT_SOURCE_DIR}/cmake/Android.cmake)
cartucho_android_guard()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(JUCE_WEB_BROWSER 0 CACHE BOOL "Disable JUCE web browser" FORCE)
set(JUCE_USE_CURL 0 CACHE BOOL "Disable JUCE CURL" FORCE)
add_compile_definitions(JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)

add_subdirectory(third_party/JUCE)
include(${PROJECT_SOURCE_DIR}/cmake/Ios.cmake)

set(cartucho_juce_modules
    juce_core
    juce_events
    juce_data_structures
    juce_graphics
    juce_gui_basics
    juce_gui_extra
    juce_audio_basics
    juce_audio_devices
    juce_audio_formats
    juce_audio_utils
    juce_audio_processors
    juce_dsp
    juce_cryptography)
set(cartucho_juce_targets)
set(cartucho_juce_includes "${PROJECT_SOURCE_DIR}/third_party/JUCE/modules")
set(cartucho_juce_definitions JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
foreach(module IN LISTS cartucho_juce_modules)
    set(module_target "juce::${module}")
    list(APPEND cartucho_juce_targets "${module_target}")
    get_target_property(module_includes "${module_target}" INTERFACE_INCLUDE_DIRECTORIES)
    get_target_property(module_definitions "${module_target}" INTERFACE_COMPILE_DEFINITIONS)
    if(module_includes)
        list(APPEND cartucho_juce_includes ${module_includes})
    endif()
    if(module_definitions)
        list(APPEND cartucho_juce_definitions ${module_definitions})
    endif()
    list(APPEND cartucho_juce_definitions "JUCE_MODULE_AVAILABLE_${module}=1")
endforeach()
list(REMOVE_DUPLICATES cartucho_juce_includes)
list(REMOVE_DUPLICATES cartucho_juce_definitions)
add_library(cartucho_juce STATIC cartucho_juce_anchor.cpp)
target_link_libraries(cartucho_juce PRIVATE ${cartucho_juce_targets})
target_include_directories(cartucho_juce INTERFACE ${cartucho_juce_includes})
target_compile_definitions(cartucho_juce INTERFACE ${cartucho_juce_definitions})
# Fila de MIDI do ALSA no tamanho máximo, sem alterar o JUCE (ver cmake/alsa_midi_queue.cpp).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(cartucho_juce PRIVATE cmake/alsa_midi_queue.cpp)
    target_compile_definitions(cartucho_juce PRIVATE snd_seq_open=synthhub_snd_seq_open)
endif()

# Fontes C dos firmwares em builds Apple (ver cmake/apple_firmware.h). Não afeta C++ nem Objective-C++.
if(APPLE)
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:-D_DARWIN_C_SOURCE>")
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:SHELL:-include \"${PROJECT_SOURCE_DIR}/cmake/apple_firmware.h\">")
endif()

option(SYNTHHUB_BASE_ONLY "App só com os firmwares que acompanham o Synth Hub; os demais como pacotes .shfw" OFF)
set(SYNTHHUB_PACK_KEY_ID "" CACHE STRING "Identificador da chave pública dos pacotes de firmware")
set(SYNTHHUB_PACK_PUBLIC_KEY "" CACHE STRING "Chave pública Ed25519 (64 dígitos hex) aceita pelo app")
if(UNIX AND NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CARTUCHO_HAS_PACKS ON)
endif()

include(${PROJECT_SOURCE_DIR}/cmake/FirmwarePack.cmake)

file(GLOB module_dirs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*/CMakeLists.txt")
foreach(module_cmake IN LISTS module_dirs)
    get_filename_component(module_dir "${module_cmake}" DIRECTORY)
    add_subdirectory("${module_dir}")
endforeach()

set(CARTUCHO_SOURCE_URL "https://github.com/jonigund/synthhub" CACHE STRING "Endereço do código-fonte mostrado na tela Sobre")
target_compile_definitions(cartucho_ui PRIVATE "CARTUCHO_SOURCE_URL=\"${CARTUCHO_SOURCE_URL}\"")

# Conteúdo compartilhado: disponível no build de desenvolvimento e no pacote instalado.
file(COPY "${PROJECT_SOURCE_DIR}/assets" DESTINATION "${CMAKE_BINARY_DIR}")
if(APPLE)
    install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/" DESTINATION "Synth Hub.app/Contents/Resources/assets")
else()
    install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/" DESTINATION "bin/assets")
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/licencas/LICENCAS.md"
        DESTINATION "share/doc/synth-hub")
    install(FILES "${PROJECT_SOURCE_DIR}/third_party/JUCE/LICENSE.md"
        DESTINATION "share/doc/synth-hub/third-party/JUCE")
    install(FILES "${PROJECT_SOURCE_DIR}/third_party/monocypher/LICENCE.md"
        DESTINATION "share/doc/synth-hub/third-party/monocypher")
    file(GLOB firmware_dirs LIST_DIRECTORIES true RELATIVE "${PROJECT_SOURCE_DIR}/third_party/firmwares"
        "${PROJECT_SOURCE_DIR}/third_party/firmwares/*")
    foreach(firmware IN LISTS firmware_dirs)
        if(firmware MATCHES "^(smktron|fmel1)$" AND NOT SYNTHHUB_INCLUDE_NONCOMMERCIAL)
            continue()
        endif()
        install(DIRECTORY "${PROJECT_SOURCE_DIR}/third_party/firmwares/${firmware}/"
            DESTINATION "share/doc/synth-hub/third-party/firmwares/${firmware}"
            DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
            FILES_MATCHING PATTERN "LICENSE" PATTERN "LICENSING.md" PATTERN "CREDITS.md" PATTERN "NOTICE-*.md"
                PATTERN "LICENSES/*" PATTERN "*-LICENSE.txt" PATTERN "OFL-*.txt")
    endforeach()
    install(FILES "${PROJECT_SOURCE_DIR}/packaging/linux/synth-hub.desktop"
        DESTINATION "share/applications")
    install(FILES "${PROJECT_SOURCE_DIR}/packaging/linux/br.com.synthhub.app.metainfo.xml"
        DESTINATION "share/metainfo")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()

if(CARTUCHO_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
