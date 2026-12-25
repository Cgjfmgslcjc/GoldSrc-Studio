#include "gles_viewport.hpp"

#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <limits>

namespace goldsrc::android_viewport {
namespace {

struct GpuVertex {
    float position[3];
    float uv[2];
};

const char* kVertexShader = R"(#version 300 es
layout(location=0) in vec3 aPosition;
layout(location=1) in vec2 aUv;
uniform mat4 uViewProjection;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
})";

const char* kFragmentShader = R"(#version 300 es
precision highp float;
in highp vec2 vUv;
uniform sampler2D uTexture;
uniform bool uUseTexture;
uniform bool uAlphaTest;
uniform vec4 uColor;
uniform float uOpacity;
uniform bool uHighlight;
out vec4 outColor;
void main() {
    vec4 texel = uUseTexture ? texture(uTexture, vUv) : uColor;
    // GoldSrc {masked textures are cutouts, not blended translucent surfaces.
    // Discarding transparent palette pixels preserves depth for solid texels.
    if (uAlphaTest && texel.a < 0.5) discard;
    outColor = uHighlight ? mix(texel, vec4(1.0, 0.58, 0.08, 1.0), 0.72) : texel;
    outColor.a *= uOpacity;
})";

GLuint compile_shader(GLenum type, const char* source, std::string& error) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint status = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status == GL_TRUE) return shader;
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length > 1 ? length : 1), '\0');
    glGetShaderInfoLog(shader, length, nullptr, log.data());
    error = "GLSL shader compilation failed: " + log;
    glDeleteShader(shader);
    return 0;
}

GLuint make_program(std::string& error) {
    const GLuint vertex = compile_shader(GL_VERTEX_SHADER, kVertexShader, error);
    if (!vertex) return 0;
    const GLuint fragment = compile_shader(GL_FRAGMENT_SHADER, kFragmentShader, error);
    if (!fragment) {
        glDeleteShader(vertex);
        return 0;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint status = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    if (status == GL_TRUE) return program;
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length > 1 ? length : 1), '\0');
    glGetProgramInfoLog(program, length, nullptr, log.data());
    error = "GLSL program link failed: " + log;
    glDeleteProgram(program);
    return 0;
}

} // namespace

GlesViewport::~GlesViewport() { release(); }

bool GlesViewport::initialize(std::string& error) {
    if (program_) return true;
    program_ = make_program(error);
    if (!program_) return false;
    matrix_location_ = glGetUniformLocation(program_, "uViewProjection");
    use_texture_location_ = glGetUniformLocation(program_, "uUseTexture");
    color_location_ = glGetUniformLocation(program_, "uColor");
    sampler_location_ = glGetUniformLocation(program_, "uTexture");
    opacity_location_ = glGetUniformLocation(program_, "uOpacity");
    alpha_test_location_ = glGetUniformLocation(program_, "uAlphaTest");
    highlight_location_ = glGetUniformLocation(program_, "uHighlight");
    glGenVertexArrays(1, &vertex_array_);
    glGenBuffers(1, &vertex_buffer_);
    glGenBuffers(1, &index_buffer_);
    glGenVertexArrays(1, &marker_vertex_array_);
    glGenBuffers(1, &marker_vertex_buffer_);
    if (!vertex_array_ || !vertex_buffer_ || !index_buffer_ || !marker_vertex_array_ || !marker_vertex_buffer_) {
        error = "OpenGL ES could not allocate viewport buffers";
        release();
        return false;
    }
    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void*>(offsetof(GpuVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void*>(offsetof(GpuVertex, uv)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glBindVertexArray(0);
    glBindVertexArray(marker_vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, marker_vertex_buffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<void*>(offsetof(GpuVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<void*>(offsetof(GpuVertex, uv)));
    glBindVertexArray(0);
    glUseProgram(program_);
    glUniform1i(sampler_location_, 0);
    glUseProgram(0);
    return true;
}

bool GlesViewport::upload(const goldsrc::renderer::Mesh& mesh, std::string& error) {
    if (!program_ && !initialize(error)) return false;
    if (mesh.indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        error = "viewport index count exceeds OpenGL draw limits";
        return false;
    }
    std::vector<GpuVertex> vertices;
    vertices.reserve(mesh.vertices.size());
    for (const auto& vertex : mesh.vertices) {
        vertices.push_back({{vertex.position.x, vertex.position.y, vertex.position.z},
                            {vertex.uv.u, vertex.uv.v}});
    }

    std::vector<GpuTexture> new_textures(mesh.textures.size());
    for (std::size_t i = 0; i < mesh.textures.size(); ++i) {
        const auto& source = mesh.textures[i];
        if (source.width == 0 || source.height == 0 ||
            source.width > static_cast<std::uint32_t>(std::numeric_limits<GLsizei>::max()) ||
            source.height > static_cast<std::uint32_t>(std::numeric_limits<GLsizei>::max()) ||
            source.pixels.size() != static_cast<std::size_t>(source.width) * source.height) {
            error = "viewport received a malformed RGBA texture";
            for (auto& texture : new_textures) if (texture.id) glDeleteTextures(1, &texture.id);
            return false;
        }
        glGenTextures(1, &new_textures[i].id);
        glBindTexture(GL_TEXTURE_2D, new_textures[i].id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(source.width),
                     static_cast<GLsizei>(source.height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     source.pixels.data());
        new_textures[i].transparent = source.has_transparency;
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GpuVertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                 mesh.indices.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    for (auto& texture : textures_) if (texture.id) glDeleteTextures(1, &texture.id);
    textures_ = std::move(new_textures);
    faces_ = mesh.faces;
    index_count_ = static_cast<GLsizei>(mesh.indices.size());
    return true;
}

void GlesViewport::resize(int width, int height) {
    width_ = width > 0 ? width : 1;
    height_ = height > 0 ? height : 1;
    glViewport(0, 0, width_, height_);
}

void GlesViewport::draw(const goldsrc::renderer::Camera& camera) {
    if (!program_) return;
    goldsrc::renderer::Mat4 matrix;
    goldsrc::renderer::ViewportError error;
    if (!goldsrc::renderer::build_view_projection(
            camera, static_cast<std::uint32_t>(width_),
            static_cast<std::uint32_t>(height_), matrix, &error)) return;

    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glClearColor(0.105f, 0.115f, 0.135f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program_);
    glUniformMatrix4fv(matrix_location_, 1, GL_FALSE, matrix.values.data());
    glBindVertexArray(vertex_array_);
    glActiveTexture(GL_TEXTURE0);

    glUniform1i(highlight_location_, GL_FALSE);
    // Opaque faces first; masked pixels use their palette-derived alpha.
    for (int transparent_pass = 0; transparent_pass < 2; ++transparent_pass) {
        if (transparent_pass) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        }
        for (const auto& face : faces_) {
            const std::uint64_t face_end = static_cast<std::uint64_t>(face.first_index) + face.index_count;
            if (face.index_count % 3 != 0 || face_end > static_cast<std::uint64_t>(index_count_)) continue;
            const bool has_texture = face.texture_found && face.texture_index < textures_.size();
            const bool entity_transparent = face.opacity < 0.999f;
            if (entity_transparent && !show_transparent_entities_) continue;
            const bool alpha_test = has_texture && textures_[face.texture_index].transparent;
            const bool transparent = entity_transparent;
            if (static_cast<int>(transparent) != transparent_pass) continue;
            glUniform1f(opacity_location_, face.opacity);
            glUniform1i(alpha_test_location_, alpha_test ? GL_TRUE : GL_FALSE);
            if (has_texture) {
                glUniform1i(use_texture_location_, GL_TRUE);
                glBindTexture(GL_TEXTURE_2D, textures_[face.texture_index].id);
            } else {
                glUniform1i(use_texture_location_, GL_FALSE);
                glUniform4f(color_location_, 0.58f, 0.60f, 0.64f, 1.0f);
            }
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(face.index_count),
                           GL_UNSIGNED_INT,
                           reinterpret_cast<void*>(static_cast<std::uintptr_t>(face.first_index) *
                                                   sizeof(std::uint32_t)));
        }
        if (transparent_pass) {
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }
    // Highlight the selected MAP face independently of the texture browser.
    if (selected_entity_ != static_cast<std::size_t>(-1) && selected_brush_ != static_cast<std::size_t>(-1) && selected_face_ != static_cast<std::size_t>(-1)) {
        const auto selected = std::find_if(faces_.begin(), faces_.end(), [&](const auto& face) { return face.entity_index == selected_entity_ && face.brush_index == selected_brush_ && face.face_index == selected_face_; });
        if (selected != faces_.end()) {
            glDepthMask(GL_FALSE); glDepthFunc(GL_LEQUAL); glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -1.0f);
            const bool has_texture = selected->texture_found && selected->texture_index < textures_.size();
            glUniform1i(highlight_location_, GL_TRUE);
            glUniform1i(alpha_test_location_, has_texture && textures_[selected->texture_index].transparent ? GL_TRUE : GL_FALSE);
            glUniform1f(opacity_location_, 1.0f);
            if (has_texture) { glUniform1i(use_texture_location_, GL_TRUE); glBindTexture(GL_TEXTURE_2D, textures_[selected->texture_index].id); }
            else { glUniform1i(use_texture_location_, GL_FALSE); glUniform4f(color_location_, 0.58f, 0.60f, 0.64f, 1.0f); }
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(selected->index_count), GL_UNSIGNED_INT, reinterpret_cast<void*>(static_cast<std::uintptr_t>(selected->first_index) * sizeof(std::uint32_t)));
            glDisable(GL_POLYGON_OFFSET_FILL); glDepthMask(GL_TRUE); glUniform1i(highlight_location_, GL_FALSE);
        }
    }
    if (!entity_markers_.empty() && entity_markers_.size() % 6 == 0) {
        std::vector<GpuVertex> marker_vertices;
        marker_vertices.reserve(entity_markers_.size() / 3);
        for (std::size_t i = 0; i + 2 < entity_markers_.size(); i += 3)
            marker_vertices.push_back({{entity_markers_[i], entity_markers_[i + 1], entity_markers_[i + 2]}, {0.0f, 0.0f}});
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        glBindVertexArray(marker_vertex_array_);
        glBindBuffer(GL_ARRAY_BUFFER, marker_vertex_buffer_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(marker_vertices.size() * sizeof(GpuVertex)), marker_vertices.data(), GL_DYNAMIC_DRAW);
        glUniform1i(use_texture_location_, GL_FALSE);
        glUniform1i(alpha_test_location_, GL_FALSE);
        glUniform1f(opacity_location_, 1.0f);
        glUniform4f(color_location_, 0.95f, 0.72f, 0.24f, 1.0f);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(marker_vertices.size()));
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

void GlesViewport::release() {
    for (auto& texture : textures_) if (texture.id) glDeleteTextures(1, &texture.id);
    textures_.clear();
    if (index_buffer_) glDeleteBuffers(1, &index_buffer_);
    if (vertex_buffer_) glDeleteBuffers(1, &vertex_buffer_);
    if (vertex_array_) glDeleteVertexArrays(1, &vertex_array_);
    if (marker_vertex_array_) glDeleteVertexArrays(1, &marker_vertex_array_);
    if (marker_vertex_buffer_) glDeleteBuffers(1, &marker_vertex_buffer_);
    if (program_) glDeleteProgram(program_);
    index_buffer_ = vertex_buffer_ = vertex_array_ = marker_vertex_buffer_ = marker_vertex_array_ = program_ = 0;
    faces_.clear();
    entity_markers_.clear();
    clear_selected_face();
    index_count_ = 0;
}

} // namespace goldsrc::android_viewport
