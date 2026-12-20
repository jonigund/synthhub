set(fmini1_gen "${CMAKE_BINARY_DIR}/fmini1")
set(fmini1_tree "${fmini1_gen}/source")
file(GLOB_RECURSE fmini1_upstream_c CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/firmware/*.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/tests/hostsim.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/web/emu/felucca_web.c")
file(GLOB_RECURSE fmini1_upstream_h CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/firmware/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/tests/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/web/emu/*.h")
file(GLOB_RECURSE fmini1_tools CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/tools/*.py")
file(GLOB_RECURSE fmini1_assets CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1/assets/*")
set(fmini1_generated)
foreach(input IN LISTS fmini1_upstream_c fmini1_upstream_h)
    file(RELATIVE_PATH relative "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1" "${input}")
    list(APPEND fmini1_generated "${fmini1_tree}/${relative}")
endforeach()
add_custom_command(OUTPUT ${fmini1_generated}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_fmini1.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/fmini1" "${fmini1_gen}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_fmini1.py" ${fmini1_upstream_c} ${fmini1_upstream_h} ${fmini1_tools} ${fmini1_assets}
    VERBATIM)
add_custom_target(cartucho_fmini1_host DEPENDS ${fmini1_generated})
cartucho_add_firmware(fmini1 SOURCES Fmini1Module.cpp "${fmini1_tree}/web/emu/felucca_web.c"
    INCLUDE_DIRS "${fmini1_tree}/firmware/src" "${fmini1_tree}/firmware/hal" "${fmini1_tree}/tests"
    DEFINITIONS BOARD_SMK37=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_fmini1_host)
if(NOT SYNTHHUB_BASE_ONLY)
    target_link_libraries(cartucho_firmware PUBLIC ${fmini1_FIRMWARE_TARGET})
endif()

shfw_add_module_pack(fmini1 CLASS Fmini1Module HEADER "Fmini1Module.h"
    SOURCES Fmini1Module.cpp "${fmini1_tree}/web/emu/felucca_web.c"
    INCLUDE_DIRS "${fmini1_tree}/firmware/src" "${fmini1_tree}/firmware/hal" "${fmini1_tree}/tests"
    DEFINITIONS BOARD_SMK37=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_fmini1_host)
