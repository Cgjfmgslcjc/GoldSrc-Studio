add_library(goldsrc_wad STATIC
    src/wad.cpp
)

target_include_directories(goldsrc_wad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(goldsrc_wad PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(goldsrc_wad PRIVATE /W4)
else()
    target_compile_options(goldsrc_wad PRIVATE -Wall -Wextra -Wpedantic)
endif()
