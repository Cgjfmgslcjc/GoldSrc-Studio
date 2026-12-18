add_executable(goldsrc_bsp_tests
    bsp_tests.cpp
)

target_link_libraries(goldsrc_bsp_tests PRIVATE goldsrc_bsp)
add_test(NAME goldsrc_bsp_tests COMMAND goldsrc_bsp_tests)
