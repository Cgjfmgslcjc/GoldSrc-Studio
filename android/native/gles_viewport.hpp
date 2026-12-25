#pragma once

#include "goldsrc/renderer.hpp"
#include "goldsrc/viewport.hpp"

#include <GLES3/gl3.h>
#include <string>
#include <vector>

namespace goldsrc::android_viewport {

class GlesViewport {
public:
    GlesViewport() = default;
    ~GlesViewport();
    GlesViewport(const GlesViewport&) = delete;
    GlesViewport& operator=(const GlesViewport&) = delete;

    bool initialize(std::string& error);
    bool upload(const goldsrc::renderer::Mesh& mesh, std::string& error);
    void resize(int width, int height);
    void draw(const goldsrc::renderer::Camera& camera);
    void set_show_transparent_entities(bool show) { show_transparent_entities_ = show; }
    void set_entity_markers(const std::vector<float>& markers) { entity_markers_ = markers; }
    void set_selected_face(std::size_t entity, std::size_t brush, std::size_t face) { selected_entity_ = entity; selected_brush_ = brush; selected_face_ = face; }
    void clear_selected_face() { set_selected_face(static_cast<std::size_t>(-1), static_cast<std::size_t>(-1), static_cast<std::size_t>(-1)); }
    void release();

private:
    struct GpuTexture {
        GLuint id = 0;
        bool transparent = false;
    };
    GLuint program_ = 0;
    GLuint vertex_buffer_ = 0;
    GLuint index_buffer_ = 0;
    GLuint vertex_array_ = 0;
    GLuint marker_vertex_buffer_ = 0;
    GLuint marker_vertex_array_ = 0;
    GLint matrix_location_ = -1;
    GLint use_texture_location_ = -1;
    GLint color_location_ = -1;
    GLint sampler_location_ = -1;
    GLint opacity_location_ = -1;
    GLint alpha_test_location_ = -1;
    GLint highlight_location_ = -1;
    std::size_t selected_entity_ = static_cast<std::size_t>(-1);
    std::size_t selected_brush_ = static_cast<std::size_t>(-1);
    std::size_t selected_face_ = static_cast<std::size_t>(-1);
    GLsizei index_count_ = 0;
    bool show_transparent_entities_ = true;
    int width_ = 1;
    int height_ = 1;
    std::vector<goldsrc::renderer::RenderFace> faces_;
    std::vector<GpuTexture> textures_;
    std::vector<float> entity_markers_;
};

} // namespace goldsrc::android_viewport
