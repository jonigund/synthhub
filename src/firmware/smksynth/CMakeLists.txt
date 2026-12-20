set(smk_gen "${CMAKE_BINARY_DIR}/smksynth")
set(smk_tree "${smk_gen}/source")
file(GLOB smk_firmware_inputs CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/smksynth/firmware/src/*.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/smksynth/firmware/src/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/smksynth/firmware/gen/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/smksynth/tests/host.c")
list(FILTER smk_firmware_inputs EXCLUDE REGEX "/(smksynth_brand|obv_splash)\\.h$")
set(smk_generated)
foreach(input IN LISTS smk_firmware_inputs)
    file(RELATIVE_PATH relative "${PROJECT_SOURCE_DIR}/third_party/firmwares/smksynth" "${input}")
    list(APPEND smk_generated "${smk_tree}/${relative}")
endforeach()
add_custom_command(OUTPUT ${smk_generated}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_smksynth.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/smksynth" "${smk_gen}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_smksynth.py" ${smk_firmware_inputs}
    VERBATIM)
add_custom_target(cartucho_smksynth_host DEPENDS ${smk_generated})
cartucho_add_firmware(smksynth SOURCES SmksynthModule.cpp "${smk_tree}/firmware/src/obervave.c"
    INCLUDE_DIRS "${smk_tree}/firmware/src" "${smk_tree}/firmware/gen" "${smk_tree}/tests"
    DEFINITIONS BOARD_SMK37=1 OBV_HOST=1 CARTUCHO_HOST=1 _XOPEN_SOURCE=700
    DEPENDS cartucho_smksynth_host)
target_link_libraries(cartucho_firmware PUBLIC ${smksynth_FIRMWARE_TARGET})

shfw_add_module_pack(smksynth CLASS SmksynthModule HEADER "SmksynthModule.h"
    SOURCES SmksynthModule.cpp "${smk_tree}/firmware/src/obervave.c"
    INCLUDE_DIRS "${smk_tree}/firmware/src" "${smk_tree}/firmware/gen" "${smk_tree}/tests"
    DEFINITIONS BOARD_SMK37=1 OBV_HOST=1 CARTUCHO_HOST=1 _XOPEN_SOURCE=700
    DEPENDS cartucho_smksynth_host)
