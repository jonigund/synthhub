set(skiff_gen "${CMAKE_BINARY_DIR}/skiff")
set(skiff_host "${skiff_gen}/source/web/emu/felucca_web.c")
set(skiff_assets
    "${skiff_gen}/generated/ui_fonts.h" "${skiff_gen}/generated/ui_icons.h"
    "${skiff_gen}/generated/ui_keycaps.h" "${skiff_gen}/generated/ui_palettes.h"
    "${skiff_gen}/generated/ui_pixfont.h" "${skiff_gen}/generated/ui_sprites.h"
    "${skiff_gen}/generated/felucca_tables.h" "${skiff_gen}/generated/felucca_fm6.h"
    "${skiff_gen}/generated/felucca_samples.h")
file(GLOB_RECURSE skiff_upstream_c CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/firmware/src/*.c")
file(GLOB_RECURSE skiff_upstream_inputs CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/firmware/src/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/firmware/hal/*.h"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/tests/hostsim.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/web/emu/felucca_web.c"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/tools/*.py"
    "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/assets/*")
set(skiff_generated_c "${skiff_gen}/source/tests/hostsim.c")
foreach(source IN LISTS skiff_upstream_c)
    file(RELATIVE_PATH relative "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff/firmware/src" "${source}")
    list(APPEND skiff_generated_c "${skiff_gen}/source/firmware/src/${relative}")
endforeach()
set(skiff_generated_headers "${skiff_gen}/source/firmware/hal/fm1_usb.h"
    "${skiff_gen}/source/firmware/hal/fm1_uart.h")
set(skiff_generated "${skiff_host}" ${skiff_generated_c} ${skiff_generated_headers} ${skiff_assets})
add_custom_command(OUTPUT ${skiff_generated}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_skiff.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/skiff" "${skiff_gen}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_skiff.py"
            ${skiff_upstream_c} ${skiff_upstream_inputs}
    VERBATIM)
add_custom_target(cartucho_skiff_host DEPENDS ${skiff_generated})
cartucho_add_firmware(skiff SOURCES SkiffModule.cpp "${skiff_host}"
    INCLUDE_DIRS "${skiff_gen}/generated" "${skiff_gen}/source/firmware/src"
    DEFINITIONS BOARD_SMK37=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_skiff_host)
target_link_libraries(cartucho_firmware PUBLIC ${skiff_FIRMWARE_TARGET})
shfw_add_module_pack(skiff CLASS SkiffModule HEADER "SkiffModule.h"
    SOURCES SkiffModule.cpp "${skiff_host}"
    INCLUDE_DIRS "${skiff_gen}/generated" "${skiff_gen}/source/firmware/src"
    DEFINITIONS BOARD_SMK37=1 _POSIX_C_SOURCE=200809L
    DEPENDS cartucho_skiff_host)
