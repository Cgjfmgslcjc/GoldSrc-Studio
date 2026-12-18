add_library(goldsrc_bsp STATIC
    src/bsp.cpp
)

target_include_directories(goldsrc_bsp
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(goldsrc_bsp PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(goldsrc_bsp PRIVATE /W4)
else()
    target_compile_options(goldsrc_bsp PRIVATE -Wall -Wextra -Wpedantic)
endif()
