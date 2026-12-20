file(GLOB_RECURSE s1vave_inputs CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/s1vave/firmware/*.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/s1vave/firmware/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/s1vave/tests/host.c")
set(s1vave_engine
    "${CMAKE_BINARY_DIR}/s1vave/source/firmware/src/s1vave.c")
add_custom_command(OUTPUT ${s1vave_engine}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_s1vave.py" "${PROJECT_SOURCE_DIR}/third_party/firmwares/s1vave" "${CMAKE_BINARY_DIR}/s1vave"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_s1vave.py" "${CMAKE_CURRENT_SOURCE_DIR}/../fm1_host.py" ${s1vave_inputs}
    VERBATIM)
add_custom_target(cartucho_s1vave_host DEPENDS ${s1vave_engine})
set(s1vave_includes
    "${CMAKE_BINARY_DIR}/s1vave/source/firmware/src"
    "${CMAKE_BINARY_DIR}/s1vave/source/firmware/gen"
    "${CMAKE_BINARY_DIR}/s1vave/source/firmware/hal"
    "${CMAKE_BINARY_DIR}/s1vave/source/tests")
set(s1vave_definitions BOARD_SMK37=1 OBV_HOST=1 APP_VER="2.0.1" _XOPEN_SOURCE=700 _DEFAULT_SOURCE=1)
cartucho_add_firmware(s1vave SOURCES S1vaveModule.cpp ${s1vave_engine}
    INCLUDE_DIRS ${s1vave_includes} DEFINITIONS ${s1vave_definitions} DEPENDS cartucho_s1vave_host)
target_link_libraries(cartucho_firmware PUBLIC ${s1vave_FIRMWARE_TARGET})
shfw_add_module_pack(s1vave CLASS S1vaveModule HEADER "S1vaveModule.h"
    SOURCES S1vaveModule.cpp ${s1vave_engine}
    INCLUDE_DIRS ${s1vave_includes} DEFINITIONS ${s1vave_definitions} DEPENDS cartucho_s1vave_host)
