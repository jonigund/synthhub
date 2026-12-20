file(GLOB_RECURSE obervave_inputs CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/obervave/firmware/*.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/obervave/firmware/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/obervave/tests/host.c")
set(obervave_engine
    "${CMAKE_BINARY_DIR}/obervave/source/firmware/src/obervave.c")
add_custom_command(OUTPUT ${obervave_engine}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_obervave.py" "${PROJECT_SOURCE_DIR}/third_party/firmwares/obervave" "${CMAKE_BINARY_DIR}/obervave"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_obervave.py" "${CMAKE_CURRENT_SOURCE_DIR}/../fm1_host.py" ${obervave_inputs}
    VERBATIM)
add_custom_target(cartucho_obervave_host DEPENDS ${obervave_engine})
set(obervave_includes
    "${CMAKE_BINARY_DIR}/obervave/source/firmware/src"
    "${CMAKE_BINARY_DIR}/obervave/source/firmware/gen"
    "${CMAKE_BINARY_DIR}/obervave/source/firmware/hal"
    "${CMAKE_BINARY_DIR}/obervave/source/tests")
set(obervave_definitions BOARD_SMK37=1 OBV_HOST=1 APP_VER="3.8" _XOPEN_SOURCE=700 _DEFAULT_SOURCE=1)
cartucho_add_firmware(obervave SOURCES ObervaveModule.cpp ${obervave_engine}
    INCLUDE_DIRS ${obervave_includes} DEFINITIONS ${obervave_definitions} DEPENDS cartucho_obervave_host)
target_link_libraries(cartucho_firmware PUBLIC ${obervave_FIRMWARE_TARGET})
shfw_add_module_pack(obervave CLASS ObervaveModule HEADER "ObervaveModule.h"
    SOURCES ObervaveModule.cpp ${obervave_engine}
    INCLUDE_DIRS ${obervave_includes} DEFINITIONS ${obervave_definitions} DEPENDS cartucho_obervave_host)
