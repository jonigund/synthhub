# Biblioteca de pacote (.shfw) a partir de um FirmwareModule em C++. Exporta só shfw_entry.
if(CARTUCHO_HAS_PACKS)
    add_library(shfw_runtime STATIC "${PROJECT_SOURCE_DIR}/src/packs/module/pack_runtime.cpp")
    target_include_directories(shfw_runtime PUBLIC "${PROJECT_SOURCE_DIR}/src"
        $<TARGET_PROPERTY:cartucho_juce,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(shfw_runtime PUBLIC
        $<TARGET_PROPERTY:cartucho_juce,INTERFACE_COMPILE_DEFINITIONS>)
    target_link_libraries(shfw_runtime PRIVATE juce::juce_core)
    set_target_properties(shfw_runtime PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
endif()

function(shfw_add_module_pack id)
    cmake_parse_arguments(PK "" "CLASS;HEADER" "SOURCES;INCLUDE_DIRS;DEFINITIONS;DEPENDS" ${ARGN})
    if(NOT CARTUCHO_HAS_PACKS)
        return()
    endif()
    if(APPLE)
        # Mesmo motivo de cartucho_add_firmware: o JUCE precisa das funções do macOS junto com _POSIX_C_SOURCE.
        list(APPEND PK_DEFINITIONS _DARWIN_C_SOURCE=1)
    endif()
    add_library(shfw_${id} MODULE ${PK_SOURCES} "${PROJECT_SOURCE_DIR}/src/packs/module/module_pack.cpp")
    target_include_directories(shfw_${id} PRIVATE ${PK_INCLUDE_DIRS} "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(shfw_${id} PRIVATE ${PK_DEFINITIONS}
        SHFW_MODULE_CLASS=${PK_CLASS} "SHFW_MODULE_HEADER=\"${PK_HEADER}\"")
    cartucho_firmware_statics(shfw_${id} ${id})
    target_link_libraries(shfw_${id} PRIVATE shfw_runtime)
    set_target_properties(shfw_${id} PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    if(PK_DEPENDS)
        add_dependencies(shfw_${id} ${PK_DEPENDS})
    endif()
    if(NOT APPLE)
        target_link_options(shfw_${id} PRIVATE "LINKER:--no-undefined" "LINKER:--exclude-libs,ALL"
            "LINKER:-Bsymbolic")
        target_link_libraries(shfw_${id} PRIVATE m)
    endif()
endfunction()
