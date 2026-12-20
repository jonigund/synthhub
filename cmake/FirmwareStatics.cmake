# Memória própria para as variáveis do código C de cada firmware, para o app devolvê-la ao estado de fábrica
# toda vez que liga o firmware (src/firmware/FirmwareStatics.h). Sem isso, restos da sessão anterior mudam o som.
#   Clang (Android, macOS): o cabeçalho gerado separa as variáveis com #pragma clang section.
#   GCC (Linux): não tem esse pragma; scripts/firmware_statics_cc.py renomeia as seções depois de compilar.
set(CARTUCHO_STATICS_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
function(cartucho_firmware_statics target id)
    # O Mach-O aceita até 16 letras no nome da seção.
    string(REPLACE "_copy_" "" id "${id}")
    set(header "${CMAKE_BINARY_DIR}/fwstatics/${id}.h")
    file(CONFIGURE OUTPUT "${header}" CONTENT [=[/* Gerado por cmake/FirmwareStatics.cmake. */
#pragma once
#ifndef section
/* Escolhe a memória do microcontrolador; aqui não tem função. */
#define section(...) used
#endif
#if defined(__clang__) && defined(__APPLE__)
#pragma clang section bss="__DATA,fwb_@id@" data="__DATA,fwd_@id@"
#elif defined(__clang__)
#pragma clang section bss="fwb_@id@" data="fwd_@id@"
#endif
]=] @ONLY)
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:SHELL:-include \"${header}\">")
    target_compile_definitions(${target} PRIVATE CARTUCHO_STATICS_ID=${id})
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        set(launcher "${CARTUCHO_STATICS_ROOT}/scripts/firmware_statics_cc.py")
        set_target_properties(${target} PROPERTIES
            C_COMPILER_LAUNCHER "${Python3_EXECUTABLE};${launcher};${CMAKE_OBJCOPY};${id}")
        get_target_property(sources ${target} SOURCES)
        foreach(source IN LISTS sources)
            if(source MATCHES "\\.c$")
                set_property(SOURCE "${source}" APPEND PROPERTY OBJECT_DEPENDS "${launcher}")
            endif()
        endforeach()
    endif()
endfunction()
