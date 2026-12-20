set(x0x_gen_dir "${CMAKE_BINARY_DIR}/x0x")
set(x0x_host "${x0x_gen_dir}/source/host/x0x_host.c")
set(x0x_src "${x0x_gen_dir}/source/firmware/src")
set(x0x_sources X0XModule.cpp "${x0x_host}"
    "${x0x_src}/dsp/drum909.c" "${x0x_src}/dsp/drum808.c" "${x0x_src}/dsp/bass303.c"
    "${x0x_src}/dsp/breaks.c" "${x0x_src}/dsp/fxbus.c" "${x0x_src}/dsp/master.c"
    "${x0x_src}/seq/sequencer.c" "${x0x_src}/seq/tb3po.c" "${x0x_src}/seq/pattern.c"
    "${x0x_src}/seq/motion.c" "${x0x_src}/app/engine.c")
# Todas as fontes geradas precisam ser saídas do comando, senão um build limpo falha na configuração.
set(x0x_generated ${x0x_sources})
list(REMOVE_ITEM x0x_generated X0XModule.cpp)
add_custom_command(OUTPUT ${x0x_generated}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_x0x.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/x0x" "${x0x_gen_dir}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_x0x.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/x0x/host/x0x_host.c"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/x0x/firmware/src/app/ui.c"
    VERBATIM)
add_custom_target(cartucho_x0x_host DEPENDS "${x0x_host}")
cartucho_add_firmware(x0x SOURCES ${x0x_sources}
    INCLUDE_DIRS "${x0x_src}/app" "${x0x_src}/dsp" "${x0x_src}/seq" "${x0x_gen_dir}/source/build/gen"
    DEFINITIONS X0X_HOST=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_x0x_host)
if(NOT SYNTHHUB_BASE_ONLY)
    target_link_libraries(cartucho_firmware PUBLIC ${x0x_FIRMWARE_TARGET})
endif()
shfw_add_module_pack(x0x CLASS X0XModule HEADER "X0XModule.h"
    SOURCES ${x0x_sources}
    INCLUDE_DIRS "${x0x_src}/app" "${x0x_src}/dsp" "${x0x_src}/seq" "${x0x_gen_dir}/source/build/gen"
    DEFINITIONS X0X_HOST=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_x0x_host)
