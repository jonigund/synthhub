set(snoop_gen_dir "${CMAKE_BINARY_DIR}/snoop37")
set(snoop_generated
    "${snoop_gen_dir}/generated/felucca_tables.h"
    "${snoop_gen_dir}/generated/felucca_samples.h"
    "${snoop_gen_dir}/generated/felucca_drumkits.h"
    "${snoop_gen_dir}/generated/felucca_fm6.h"
    "${snoop_gen_dir}/generated/felucca_font.h"
    "${snoop_gen_dir}/generated/felucca_icons.h")
add_custom_command(OUTPUT ${snoop_generated}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_snoop.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/snoop37" "${snoop_gen_dir}"
            "${CMAKE_CURRENT_SOURCE_DIR}/host"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_snoop.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/host/cartucho_host_main.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/host/Snoop37Host.h"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/snoop37/firmware/host/preview.c"
    VERBATIM)
add_custom_target(cartucho_snoop37_assets DEPENDS ${snoop_generated})
set(snoop_root "${snoop_gen_dir}/source")
set(snoop_sources Snoop37Module.cpp Snoop37Engine.c)
set(snoop_includes "${CMAKE_CURRENT_SOURCE_DIR}/host" "${snoop_root}/firmware/host"
    "${snoop_root}/firmware/src" "${snoop_root}/firmware/hal" "${snoop_gen_dir}/generated")
cartucho_add_firmware(snoop37 SOURCES ${snoop_sources}
    INCLUDE_DIRS ${snoop_includes}
    DEFINITIONS BOARD_SMK37=1 SNOOP37=1 FELUCCA_FLASH=1 FELUCCA_OTA=0 FELUCCA_CPU1=0 FELUCCA_UAC=0 FELUCCA_CDC=0 FELUCCA_UART=0 FELUCCA_ICONS=0
    DEPENDS cartucho_snoop37_assets)
target_link_libraries(cartucho_firmware PUBLIC ${snoop37_FIRMWARE_TARGET})
shfw_add_module_pack(snoop37 CLASS Snoop37Module HEADER "Snoop37Module.h"
    SOURCES ${snoop_sources}
    INCLUDE_DIRS ${snoop_includes}
    DEFINITIONS BOARD_SMK37=1 SNOOP37=1 FELUCCA_FLASH=1 FELUCCA_OTA=0 FELUCCA_CPU1=0 FELUCCA_UAC=0 FELUCCA_CDC=0 FELUCCA_UART=0 FELUCCA_ICONS=0
    DEPENDS cartucho_snoop37_assets)
