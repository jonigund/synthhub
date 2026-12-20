# As fitas são só para uso não comercial: ficam fora do build de produção, como o SMKTRON.
if(NOT SYNTHHUB_INCLUDE_NONCOMMERCIAL)
    return()
endif()
file(GLOB_RECURSE fmel1_inputs CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmel1/firmware/*.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmel1/firmware/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmel1/web/emu/*.c")
set(fmel1_engine
    "${CMAKE_BINARY_DIR}/fmel1/source/firmware/src/mel.c")
add_custom_command(OUTPUT ${fmel1_engine}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_fmel1.py" "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmel1" "${CMAKE_BINARY_DIR}/fmel1"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_fmel1.py" "${CMAKE_CURRENT_SOURCE_DIR}/../fm1_host.py" ${fmel1_inputs}
    VERBATIM)
add_custom_target(cartucho_fmel1_host DEPENDS ${fmel1_engine})
set(fmel1_includes
    "${CMAKE_BINARY_DIR}/fmel1/source/firmware/src"
    "${CMAKE_BINARY_DIR}/fmel1/source/firmware/gen"
    "${CMAKE_BINARY_DIR}/fmel1/source/firmware/hal"
    "${CMAKE_BINARY_DIR}/fmel1/source/web/emu")
set(fmel1_definitions BOARD_SMK37=1 DINGHY_WEB=1 APP_VER="1.3")
cartucho_add_firmware(fmel1 SOURCES Fmel1Module.cpp ${fmel1_engine}
    INCLUDE_DIRS ${fmel1_includes} DEFINITIONS ${fmel1_definitions} DEPENDS cartucho_fmel1_host)
target_link_libraries(cartucho_firmware PUBLIC ${fmel1_FIRMWARE_TARGET})
shfw_add_module_pack(fmel1 CLASS Fmel1Module HEADER "Fmel1Module.h"
    SOURCES Fmel1Module.cpp ${fmel1_engine}
    INCLUDE_DIRS ${fmel1_includes} DEFINITIONS ${fmel1_definitions} DEPENDS cartucho_fmel1_host)
