cmake_minimum_required(VERSION 3.16)
project(GoldSrcStudioCore VERSION 0.1.0 LANGUAGES CXX)

option(GOLDSRC_STUDIO_BUILD_TESTS "Build core unit tests" ON)

add_subdirectory(core/bsp)
add_subdirectory(core/map)
add_subdirectory(core/wad)
add_subdirectory(core/geometry)
add_subdirectory(core/material)
add_subdirectory(core/renderer)

if(ANDROID)
    add_subdirectory(android/native)
endif()

if(GOLDSRC_STUDIO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
