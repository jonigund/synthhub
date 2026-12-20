add_library(cartucho_routing STATIC
    Router.cpp
    RoutingLoader.cpp
    ParameterTargets.cpp
)
target_include_directories(cartucho_routing PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cartucho_routing PUBLIC cartucho_juce cartucho_core cartucho_profiles)
target_compile_definitions(cartucho_routing PUBLIC CARTUCHO_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
