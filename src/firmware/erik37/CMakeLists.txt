add_library(cartucho_erik37 STATIC
    Erik37Module.cpp
    Erik37App.c
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/erk.c
    )
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(erik37_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(OUTPUT "${erik37_gen_dir}/erk_bank_data.h" "${erik37_gen_dir}/erk_fonts.h"
                          "${erik37_gen_dir}/erk_art.h" "${erik37_gen_dir}/felucca_font.h"
                          "${erik37_gen_dir}/ann_words.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${erik37_gen_dir}"
    COMMAND ${Python3_EXECUTABLE}
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/tools/gen_assets.py" "${erik37_gen_dir}"
    COMMAND ${Python3_EXECUTABLE}
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/tools/gen_font.py"
            "${erik37_gen_dir}/felucca_font.h"
    COMMAND ${Python3_EXECUTABLE}
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/tools/gen_words.py"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/words.tsv"
            "${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/web/words" "${erik37_gen_dir}/ann_words.h"
    DEPENDS ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/assets/erik37.bank
            ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/tools/gen_assets.py
    VERBATIM)
add_custom_target(cartucho_erik37_assets DEPENDS "${erik37_gen_dir}/erk_bank_data.h"
    "${erik37_gen_dir}/erk_fonts.h" "${erik37_gen_dir}/erk_art.h" "${erik37_gen_dir}/felucca_font.h"
    "${erik37_gen_dir}/ann_words.h")
add_dependencies(cartucho_erik37 cartucho_erik37_assets)
target_include_directories(cartucho_erik37 PRIVATE
    "${erik37_gen_dir}"
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/include
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/device
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/lib)
target_compile_definitions(cartucho_erik37 PRIVATE BOARD_SMK37=1)
set_source_files_properties(${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/erk.c PROPERTIES
    INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/compat)
target_link_libraries(cartucho_erik37 PUBLIC cartucho_vboard cartucho_juce)
cartucho_firmware_statics(cartucho_erik37 erik37)

set(erik37_sources
    Erik37Module.cpp
    Erik37App.c
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/erk.c)
set(erik37_includes
    "${erik37_gen_dir}"
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/include
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/device
    ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/base/lib)
cartucho_add_firmware(erik37_copy_a SOURCES ${erik37_sources}
    INCLUDE_DIRS ${erik37_includes}
    DEFINITIONS BOARD_SMK37=1 CARTUCHO_ERIK37_CLASS_NAME=Erik37CopyA
    DEPENDS cartucho_erik37_assets)
cartucho_add_firmware(erik37_copy_b SOURCES ${erik37_sources}
    INCLUDE_DIRS ${erik37_includes}
    DEFINITIONS BOARD_SMK37=1 CARTUCHO_ERIK37_CLASS_NAME=Erik37CopyB
    DEPENDS cartucho_erik37_assets)
set_source_files_properties(${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/erk.c PROPERTIES
    INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/compat)
if(NOT SYNTHHUB_BASE_ONLY)
    target_link_libraries(cartucho_firmware PUBLIC ${erik37_copy_a_FIRMWARE_TARGET} ${erik37_copy_b_FIRMWARE_TARGET})
endif()

# Erik37 como biblioteca de pacote: mesmos fontes, só exporta shfw_entry.
if(UNIX AND NOT ANDROID)
    add_library(shfw_erik37 MODULE
        Erik37App.c
        ${PROJECT_SOURCE_DIR}/third_party/firmwares/erik37/app/dsp/erk.c
        ${PROJECT_SOURCE_DIR}/src/vboard/plat_shim.c
        ${PROJECT_SOURCE_DIR}/src/packs/pack_vb_forward.c
        ${PROJECT_SOURCE_DIR}/src/packs/erik37/erik37_pack.c)
    add_dependencies(shfw_erik37 cartucho_erik37_assets)
    target_include_directories(shfw_erik37 PRIVATE ${erik37_includes} ${CMAKE_CURRENT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/src/vboard)
    target_compile_definitions(shfw_erik37 PRIVATE BOARD_SMK37=1)
    set_target_properties(shfw_erik37 PROPERTIES C_VISIBILITY_PRESET hidden)
    if(NOT APPLE)
        target_link_options(shfw_erik37 PRIVATE "LINKER:--no-undefined")
        target_link_libraries(shfw_erik37 PRIVATE m)
    endif()
endif()
