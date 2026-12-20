# Testes das vozes de síntese do ATELIER (namespace cartucho::dsp::voices).
find_package(Threads REQUIRED)
add_executable(test_dsp_voices VoicesTest.cpp AliasTest.cpp ThreadOwnershipTest.cpp PitchBendTest.cpp)
target_link_libraries(test_dsp_voices PRIVATE Catch2::Catch2WithMain cartucho_dsp Threads::Threads)
include(CTest)
include(Catch)
catch_discover_tests(test_dsp_voices)

# Demonstração: gera um WAV de 8 s por timbre (ferramenta, não é teste).
add_executable(voices_demo DemoMain.cpp)
target_link_libraries(voices_demo PRIVATE cartucho_dsp)
