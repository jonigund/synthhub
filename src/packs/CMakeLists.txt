# Carregador de pacotes de firmware (ainda não ligado ao app).
if(UNIX AND NOT ANDROID)
    set(monocypher_dir "${PROJECT_SOURCE_DIR}/third_party/monocypher")
    add_library(cartucho_packs STATIC PackFirmwareModule.cpp PackFormat.cpp PackManager.cpp
        "${monocypher_dir}/monocypher.c" "${monocypher_dir}/monocypher-ed25519.c")
    target_include_directories(cartucho_packs PRIVATE "${monocypher_dir}")
    target_link_libraries(cartucho_packs PUBLIC cartucho_firmware cartucho_juce ${CMAKE_DL_LIBS})
endif()
