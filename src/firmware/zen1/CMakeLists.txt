set(zen_gen "${CMAKE_BINARY_DIR}/zen1")
set(zen_host "${zen_gen}/source/host/zen_host.c")
set(zen_fumi "${zen_gen}/source/firmware/src/dsp/fumi.c")
add_custom_command(OUTPUT "${zen_host}" "${zen_fumi}"
 COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_zen1.py" "${PROJECT_SOURCE_DIR}/third_party/firmwares/zen1" "${zen_gen}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_zen1.py" "${PROJECT_SOURCE_DIR}/third_party/firmwares/zen1/host/zen_host.c" VERBATIM)
add_custom_target(cartucho_zen1_host DEPENDS "${zen_host}")
cartucho_add_firmware(zen1 SOURCES Zen1Module.cpp "${zen_host}" "${zen_fumi}"
 INCLUDE_DIRS "${zen_gen}/source/firmware/src/app" "${zen_gen}/source/firmware/src/dsp" "${zen_gen}/source/build/gen"
 DEFINITIONS OM_HOST=1 FM_HOST=1 BOARD_SMK37=1 _POSIX_C_SOURCE=200809L
 DEPENDS cartucho_zen1_host)
if(NOT SYNTHHUB_BASE_ONLY)
    target_link_libraries(cartucho_firmware PUBLIC ${zen1_FIRMWARE_TARGET})
endif()
shfw_add_module_pack(zen1 CLASS Zen1Module HEADER "Zen1Module.h"
    SOURCES Zen1Module.cpp "${zen_host}" "${zen_fumi}"
    INCLUDE_DIRS "${zen_gen}/source/firmware/src/app" "${zen_gen}/source/firmware/src/dsp" "${zen_gen}/source/build/gen"
    DEFINITIONS OM_HOST=1 FM_HOST=1 BOARD_SMK37=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_zen1_host)
