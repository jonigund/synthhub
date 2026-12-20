add_library(cartucho_profiles STATIC
    Profile.h
    ProfileLoader.cpp
    DeviceMatcher.cpp
    JuceIdentityProbe.cpp
    ProfileMapper.h
    ProfileMapper.cpp
    AutoFit.h
    AutoFit.cpp
    PanelRouter.h
    PanelRouter.cpp
    LearnSession.h
    LearnSession.cpp
    ControlMappings.h
    ControlMappings.cpp
    Overrides.h
    Overrides.cpp)
target_include_directories(cartucho_profiles PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cartucho_profiles PUBLIC cartucho_juce cartucho_core)
