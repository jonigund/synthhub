# Android. O CMake do JUCE 8 não suporta alvos Android (third_party/JUCE/docs/CMake API.md, linha 6).
# O projeto Android é exportado pelo Projucer para android/Builds/Android: ver src/app/android/README.md.
#
# Uso no CMake raiz:
#   include(cmake/Android.cmake)
#   cartucho_android_guard()
#
# Sem esta guarda, um configure com CMAKE_SYSTEM_NAME=Android pode gerar um alvo que não foi verificado.
# Se uma versão futura do JUCE passar a suportar Android pelo CMake, remover a guarda e verificar de novo.

function(cartucho_android_guard)
    if(CMAKE_SYSTEM_NAME STREQUAL "Android")
        message(FATAL_ERROR
            "Build Android pelo CMake não é suportado pelo JUCE 8. Exporte o projeto pelo Projucer; "
            "ver src/app/android/README.md.")
    endif()
endfunction()
