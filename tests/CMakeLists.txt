add_executable(goldsrc_bsp_tests
    bsp_tests.cpp
)

target_link_libraries(goldsrc_bsp_tests PRIVATE goldsrc_bsp)
add_test(NAME goldsrc_bsp_tests COMMAND goldsrc_bsp_tests)

add_executable(goldsrc_map_tests
    map_tests.cpp
)

target_link_libraries(goldsrc_map_tests PRIVATE goldsrc_map)
add_test(NAME goldsrc_map_tests COMMAND goldsrc_map_tests)

add_executable(goldsrc_wad_tests
    wad_tests.cpp
)

target_link_libraries(goldsrc_wad_tests PRIVATE goldsrc_wad)
add_test(NAME goldsrc_wad_tests COMMAND goldsrc_wad_tests)

add_executable(goldsrc_geometry_tests
    geometry_tests.cpp
)

target_link_libraries(goldsrc_geometry_tests PRIVATE goldsrc_geometry)
add_test(NAME goldsrc_geometry_tests COMMAND goldsrc_geometry_tests)

add_executable(goldsrc_material_tests
    material_tests.cpp
)

target_link_libraries(goldsrc_material_tests PRIVATE goldsrc_material)
add_test(NAME goldsrc_material_tests COMMAND goldsrc_material_tests)

add_executable(goldsrc_renderer_tests
    renderer_tests.cpp
)

target_link_libraries(goldsrc_renderer_tests PRIVATE goldsrc_renderer)
add_test(NAME goldsrc_renderer_tests COMMAND goldsrc_renderer_tests)

add_executable(goldsrc_viewport_tests
    viewport_tests.cpp
)

target_link_libraries(goldsrc_viewport_tests PRIVATE goldsrc_renderer)
add_test(NAME goldsrc_viewport_tests COMMAND goldsrc_viewport_tests)

add_executable(goldsrc_bsp_decompiler_tests
    bsp_decompiler_tests.cpp
)
target_link_libraries(goldsrc_bsp_decompiler_tests PRIVATE goldsrc_renderer)
add_test(NAME goldsrc_bsp_decompiler_tests COMMAND goldsrc_bsp_decompiler_tests)

target_compile_definitions(goldsrc_geometry_tests PRIVATE
    GOLDSRC_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
