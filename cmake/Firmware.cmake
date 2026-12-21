include(CMakeParseArguments)
include("${CMAKE_CURRENT_LIST_DIR}/FirmwareStatics.cmake")

function(cartucho_add_firmware id)
    cmake_parse_arguments(FW "" "" "SOURCES;INCLUDE_DIRS;DEFINITIONS;DEPENDS" ${ARGN})
    if(NOT FW_SOURCES)
        message(FATAL_ERROR "cartucho_add_firmware(${id}) requires SOURCES")
    endif()
    if(APPLE)
        # No macOS, _POSIX_C_SOURCE esconde strcasecmp e outras funções que o JUCE usa; isto as devolve.
        list(APPEND FW_DEFINITIONS _DARWIN_C_SOURCE=1)
    endif()

    set(probe_target "cartucho_fw_${id}_symbols")
    set(firmware_target "cartucho_firmware_${id}")
    set(rename_header "${CMAKE_CURRENT_BINARY_DIR}/fw_${id}_rename.h")
    add_library(${probe_target} OBJECT ${FW_SOURCES})
    target_include_directories(${probe_target} PRIVATE ${FW_INCLUDE_DIRS})
    target_compile_definitions(${probe_target} PRIVATE ${FW_DEFINITIONS})
    target_link_libraries(${probe_target} PRIVATE cartucho_vboard cartucho_juce)
    if(FW_DEPENDS)
        add_dependencies(${probe_target} ${FW_DEPENDS})
    endif()
    add_custom_command(
        OUTPUT "${rename_header}"
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/scripts/prefix_symbols.py"
                --nm "${CMAKE_NM}" --id "${id}" --output "${rename_header}"
                --objects "$<JOIN:$<TARGET_OBJECTS:${probe_target}>,|>"
        # Os objetos entram como dependência de arquivo: sem isso um build incremental mantém renomes antigos.
        DEPENDS ${probe_target} "$<TARGET_OBJECTS:${probe_target}>"
                "${PROJECT_SOURCE_DIR}/scripts/prefix_symbols.py"
        VERBATIM)
    add_custom_target("${probe_target}_rename" DEPENDS "${rename_header}")

    add_library(${firmware_target} STATIC ${FW_SOURCES})
    target_include_directories(${firmware_target} PRIVATE ${FW_INCLUDE_DIRS} "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(${firmware_target} PRIVATE ${FW_DEFINITIONS})
    target_compile_options(${firmware_target} PRIVATE "SHELL:-include ${rename_header}")
    target_link_libraries(${firmware_target} PUBLIC cartucho_vboard cartucho_juce)
    add_dependencies(${firmware_target} "${probe_target}_rename")
    if(FW_DEPENDS)
        add_dependencies(${firmware_target} ${FW_DEPENDS})
    endif()
    cartucho_firmware_statics(${firmware_target} ${id})
    set("${id}_FIRMWARE_TARGET" "${firmware_target}" PARENT_SCOPE)
endfunction()
