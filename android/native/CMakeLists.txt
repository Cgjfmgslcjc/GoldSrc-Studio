add_library(goldsrc_studio SHARED
    gles_viewport.cpp
    native_bridge.cpp
)

target_include_directories(goldsrc_studio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(goldsrc_studio PRIVATE cxx_std_17)
target_link_libraries(goldsrc_studio PRIVATE
    goldsrc_renderer
    GLESv3
    android
    log
)
