if(NOT SYNTHHUB_INCLUDE_NONCOMMERCIAL)
    return()
endif()

set(smktron_gen "${CMAKE_BINARY_DIR}/smktron")
set(smktron_tree "${smktron_gen}/source")
file(GLOB_RECURSE smktron_upstream CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/smktron/firmware/firmware/*"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/smktron/firmware/web/emu/*")
set(smktron_generated)
foreach(input IN LISTS smktron_upstream)
    if(NOT IS_DIRECTORY "${input}")
        file(RELATIVE_PATH relative "${PROJECT_SOURCE_DIR}/third_party/firmwares/smktron/firmware" "${input}")
        list(APPEND smktron_generated "${smktron_tree}/${relative}")
    endif()
endforeach()
set(smktron_engine "${smktron_tree}/firmware/src/mel.c")
add_custom_command(OUTPUT ${smktron_generated}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_smktron.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/smktron" "${smktron_gen}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_smktron.py" ${smktron_upstream}
    VERBATIM)
add_custom_target(cartucho_smktron_host DEPENDS ${smktron_generated})
cartucho_add_firmware(smktron SOURCES SmktronModule.cpp "${smktron_engine}"
    INCLUDE_DIRS "${smktron_tree}/firmware/src" "${smktron_tree}/firmware/gen"
                 "${smktron_tree}/firmware/hal" "${smktron_tree}/web/emu"
    DEFINITIONS BOARD_SMK37=1 DINGHY_WEB=1 SMKTRON_SCENES=1 SMKTRON_REFINEMENTS=1 SMKTRON_PLATE=1
        SMKTRON_PAD_PALETTE=1
    DEPENDS cartucho_smktron_host)
target_compile_options(cartucho_fw_smktron_symbols PRIVATE "$<$<COMPILE_LANGUAGE:C>:-fno-builtin>")
target_compile_options(${smktron_FIRMWARE_TARGET} PRIVATE "$<$<COMPILE_LANGUAGE:C>:-fno-builtin>")
if(NOT SYNTHHUB_BASE_ONLY)
    target_link_libraries(cartucho_firmware PUBLIC ${smktron_FIRMWARE_TARGET})
endif()

shfw_add_module_pack(smktron CLASS SmktronModule HEADER "SmktronModule.h"
    SOURCES SmktronModule.cpp "${smktron_engine}"
    INCLUDE_DIRS "${smktron_tree}/firmware/src" "${smktron_tree}/firmware/gen"
                 "${smktron_tree}/firmware/hal" "${smktron_tree}/web/emu"
    DEFINITIONS BOARD_SMK37=1 DINGHY_WEB=1 SMKTRON_SCENES=1 SMKTRON_REFINEMENTS=1 SMKTRON_PLATE=1
        SMKTRON_PAD_PALETTE=1
    DEPENDS cartucho_smktron_host)
if(TARGET shfw_smktron)
    target_compile_options(shfw_smktron PRIVATE "$<$<COMPILE_LANGUAGE:C>:-fno-builtin>")
endif()
