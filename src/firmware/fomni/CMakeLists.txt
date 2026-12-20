file(GLOB_RECURSE fomni_inputs CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/firmware/*.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/firmware/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/firmware/words.tsv"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/host/omni_host.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/tools/gen_font.py"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/tools/gen_words.py"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni/web/words/*")
set(fomni_engine
    "${CMAKE_BINARY_DIR}/fomni/source/host/omni_host.c"
    "${CMAKE_BINARY_DIR}/fomni/source/firmware/src/dsp/omni.c")
add_custom_command(OUTPUT ${fomni_engine}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_fomni.py" "${PROJECT_SOURCE_DIR}/third_party/firmwares/fomni" "${CMAKE_BINARY_DIR}/fomni"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_fomni.py" "${CMAKE_CURRENT_SOURCE_DIR}/../fm1_host.py" ${fomni_inputs}
    VERBATIM)
add_custom_target(cartucho_fomni_host DEPENDS ${fomni_engine})
set(fomni_includes
    "${CMAKE_BINARY_DIR}/fomni/source/firmware/src"
    "${CMAKE_BINARY_DIR}/fomni/source/firmware/src/app"
    "${CMAKE_BINARY_DIR}/fomni/source/firmware/src/dsp"
    "${CMAKE_BINARY_DIR}/fomni/source/build/gen")
set(fomni_definitions BOARD_SMK37=1 OM_HOST=1 OM_VERSION="0.4.1" _DEFAULT_SOURCE=1)
cartucho_add_firmware(fomni SOURCES FomniModule.cpp ${fomni_engine}
    INCLUDE_DIRS ${fomni_includes} DEFINITIONS ${fomni_definitions} DEPENDS cartucho_fomni_host)
target_link_libraries(cartucho_firmware PUBLIC ${fomni_FIRMWARE_TARGET})
set_source_files_properties(${fomni_engine} PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
shfw_add_module_pack(fomni CLASS FomniModule HEADER "FomniModule.h"
    SOURCES FomniModule.cpp ${fomni_engine}
    INCLUDE_DIRS ${fomni_includes} DEFINITIONS ${fomni_definitions} DEPENDS cartucho_fomni_host)
