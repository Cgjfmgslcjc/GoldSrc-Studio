add_library(goldsrc_renderer STATIC
    src/renderer.cpp
    src/bsp_decompiler.cpp
    src/viewport.cpp
)

target_include_directories(goldsrc_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(goldsrc_renderer PUBLIC cxx_std_17)
target_link_libraries(goldsrc_renderer PUBLIC goldsrc_geometry goldsrc_material goldsrc_bsp)

if(MSVC)
    target_compile_options(goldsrc_renderer PRIVATE /W4)
else()
    target_compile_options(goldsrc_renderer PRIVATE -Wall -Wextra -Wpedantic)
endif()
