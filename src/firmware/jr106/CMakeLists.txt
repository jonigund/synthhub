set(jr106_root "${PROJECT_SOURCE_DIR}/third_party/firmwares/jr106")
file(GLOB_RECURSE jr106_inputs CONFIGURE_DEPENDS
    "${jr106_root}/firmware/src/*" "${jr106_root}/firmware/hal/*.h" "${jr106_root}/firmware/engines/src/*" "${jr106_root}/firmware/engines/tools/*.py"
    "${jr106_root}/tools/*.py" "${jr106_root}/assets/*" "${jr106_root}/web/fukiai.ttf")
set(jr106_engine "${CMAKE_BINARY_DIR}/jr106/source/host/jr106_host.c")
add_custom_command(OUTPUT ${jr106_engine}
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/prepare_jr106.py" "${jr106_root}" "${CMAKE_BINARY_DIR}/jr106"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_jr106.py" "${CMAKE_CURRENT_SOURCE_DIR}/jr106_host.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/../fm1_host.py" ${jr106_inputs}
    VERBATIM)
add_custom_target(cartucho_jr106_host DEPENDS ${jr106_engine})
set(jr106_includes
    "${CMAKE_BINARY_DIR}/jr106/source/firmware/src"
    "${CMAKE_BINARY_DIR}/jr106/source/firmware/hal"
    "${CMAKE_BINARY_DIR}/jr106/source/build/gen")
set(jr106_definitions BOARD_SMK37=1 FELUCCA_JUNO=1 FELUCCA_SLICE=0)
cartucho_add_firmware(jr106 SOURCES Jr106Module.cpp ${jr106_engine}
    INCLUDE_DIRS ${jr106_includes} DEFINITIONS ${jr106_definitions} DEPENDS cartucho_jr106_host)
target_link_libraries(cartucho_firmware PUBLIC ${jr106_FIRMWARE_TARGET})
set_source_files_properties(${jr106_engine} PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
