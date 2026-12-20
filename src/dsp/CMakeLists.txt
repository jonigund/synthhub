# Blocos de DSP de estúdio compartilhados (namespace cartucho::dsp).
# Sem JUCE e sem dependência do host: só C++20 padrão e <cmath>.
# O CMake raiz inclui este diretório automaticamente (glob de src/*/CMakeLists.txt).
add_library(cartucho_dsp STATIC
    DspCommon.cpp
    voices/PianoVoice.cpp
    voices/ElectricPianoVoice.cpp
    voices/ModalVoice.cpp
    voices/PluckVoice.cpp
    voices/PadVoice.cpp
    voices/StringsVoice.cpp
    voices/OrganVoice.cpp
    voices/ClavinetVoice.cpp)
target_include_directories(cartucho_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(cartucho_dsp PUBLIC cxx_std_20)
