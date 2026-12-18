add_library(goldsrc_material STATIC
    src/material.cpp
)

target_include_directories(goldsrc_material PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(goldsrc_material PUBLIC cxx_std_17)
target_link_libraries(goldsrc_material PUBLIC goldsrc_map goldsrc_wad)

if(MSVC)
    target_compile_options(goldsrc_material PRIVATE /W4)
else()
    target_compile_options(goldsrc_material PRIVATE -Wall -Wextra -Wpedantic)
endif()
