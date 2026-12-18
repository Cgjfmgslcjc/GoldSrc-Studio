add_library(goldsrc_map STATIC
    src/map.cpp
)

target_include_directories(goldsrc_map PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(goldsrc_map PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(goldsrc_map PRIVATE /W4)
else()
    target_compile_options(goldsrc_map PRIVATE -Wall -Wextra -Wpedantic)
endif()
