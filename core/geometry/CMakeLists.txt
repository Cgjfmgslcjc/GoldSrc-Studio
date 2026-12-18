add_library(goldsrc_geometry STATIC
    src/geometry.cpp
)

target_include_directories(goldsrc_geometry PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(goldsrc_geometry PUBLIC goldsrc_map)
target_compile_features(goldsrc_geometry PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(goldsrc_geometry PRIVATE /W4)
else()
    target_compile_options(goldsrc_geometry PRIVATE -Wall -Wextra -Wpedantic)
endif()
