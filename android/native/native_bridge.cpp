#include "gles_viewport.hpp"

#include "goldsrc/map.hpp"
#include "goldsrc/bsp.hpp"
#include "goldsrc/bsp_decompiler.hpp"
#include "goldsrc/material.hpp"
#include "goldsrc/renderer.hpp"
#include "goldsrc/viewport.hpp"
#include "goldsrc/geometry.hpp"

// BSP surfaces are triangulated by the shared core decompiler before GPU upload.

#include <jni.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <optional>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {
std::unique_ptr<goldsrc::android_viewport::GlesViewport> g_viewport;
goldsrc::renderer::Camera g_camera;
goldsrc::material::Library g_materials;
float g_view_yaw = 0.0f;
float g_view_pitch = 0.0f;
bool g_view_initialized = false;
std::vector<float> g_wireframe;
std::vector<float> g_selected_wireframe;
goldsrc::renderer::Mesh g_mesh;
std::size_t g_selected_entity = std::numeric_limits<std::size_t>::max();
std::size_t g_selected_brush = std::numeric_limits<std::size_t>::max();
std::size_t g_selected_face = std::numeric_limits<std::size_t>::max();
std::vector<std::pair<std::size_t, std::size_t>> g_selected_brushes;
std::vector<std::pair<std::size_t, goldsrc::map::Brush>> g_brush_clipboard;
float g_clipboard_offset = 16.0f;
int g_viewport_width = 1, g_viewport_height = 1;
goldsrc::map::Document g_document;
std::vector<goldsrc::map::Document> g_undo_stack;
std::vector<goldsrc::map::Document> g_redo_stack;
bool g_map_editable = false;
bool g_show_transparent_entities = true;

struct ActiveVertexEdit {
    bool active = false;
    std::size_t entity = std::numeric_limits<std::size_t>::max();
    std::size_t brush = std::numeric_limits<std::size_t>::max();
    int view = -1;
    bool undo_recorded = false;
    std::size_t endpoint_count = 0;
    goldsrc::map::Vec3 endpoints[2]{};
};
ActiveVertexEdit g_active_vertex_edit;

void push_undo_state() {
    if (!g_map_editable) return;
    g_undo_stack.push_back(g_document);
    if (g_undo_stack.size() > 64) g_undo_stack.erase(g_undo_stack.begin());
    g_redo_stack.clear();
}

goldsrc::renderer::Mesh make_demo_mesh() {
    using namespace goldsrc::renderer;
    Mesh mesh;
    const goldsrc::map::Vec3 positions[] = {
        {-48,-48,-48},{48,-48,-48},{48,48,-48},{-48,48,-48},
        {-48,-48,48},{48,-48,48},{48,48,48},{-48,48,48}
    };
    const std::uint32_t faces[][6] = {
        {0,1,2,0,2,3},{4,6,5,4,7,6},{0,4,5,0,5,1},
        {3,2,6,3,6,7},{0,3,7,0,7,4},{1,5,6,1,6,2}
    };
    const Vec2 uvs[]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
    for (const auto& face : faces) {
        RenderFace render_face;
        render_face.first_index=static_cast<std::uint32_t>(mesh.indices.size());
        render_face.index_count=6;
        for (int i=0;i<6;++i) {
            const auto p=positions[face[i]];
            mesh.vertices.push_back({{p.x,p.y,p.z},{0,0,1},uvs[i]});
            mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()-1));
        }
        mesh.faces.push_back(render_face);
    }
    return mesh;
}

using PointKey = std::array<std::int64_t, 3>;

PointKey point_key(const goldsrc::renderer::RenderVertex& vertex) {
    constexpr double precision = 1000.0;
    return {static_cast<std::int64_t>(std::llround(vertex.position.x * precision)),
            static_cast<std::int64_t>(std::llround(vertex.position.y * precision)),
            static_cast<std::int64_t>(std::llround(vertex.position.z * precision))};
}

void build_wireframe_for(const goldsrc::renderer::Mesh& mesh, std::vector<float>& output,
                         bool filter_brush = false, std::size_t entity = 0, std::size_t brush = 0) {
    output.clear();
    using EdgeKey = std::pair<PointKey, PointKey>;
    std::set<EdgeKey> emitted;
    for (const auto& face : mesh.faces) {
        if (filter_brush && (face.entity_index != entity || face.brush_index != brush)) continue;
        std::map<EdgeKey, std::pair<unsigned, std::pair<PointKey, PointKey>>> edges;
        const std::uint64_t end = static_cast<std::uint64_t>(face.first_index) + face.index_count;
        if (face.index_count % 3 != 0 || end > mesh.indices.size()) continue;
        for (std::uint32_t offset = 0; offset < face.index_count; offset += 3) {
            const std::uint32_t ids[3] = {
                mesh.indices[face.first_index + offset],
                mesh.indices[face.first_index + offset + 1],
                mesh.indices[face.first_index + offset + 2]
            };
            for (int side = 0; side < 3; ++side) {
                if (ids[side] >= mesh.vertices.size() || ids[(side + 1) % 3] >= mesh.vertices.size()) continue;
                const auto a = point_key(mesh.vertices[ids[side]]);
                const auto b = point_key(mesh.vertices[ids[(side + 1) % 3]]);
                const EdgeKey key = a < b ? EdgeKey{a,b} : EdgeKey{b,a};
                auto& entry = edges[key];
                ++entry.first;
                entry.second = {key.first, key.second};
            }
        }
        for (const auto& item : edges) {
            if (item.second.first != 1 || !emitted.insert(item.first).second) continue;
            const auto& a = item.second.second.first;
            const auto& b = item.second.second.second;
            output.insert(output.end(), {
                static_cast<float>(a[0] / 1000.0), static_cast<float>(a[1] / 1000.0), static_cast<float>(a[2] / 1000.0),
                static_cast<float>(b[0] / 1000.0), static_cast<float>(b[1] / 1000.0), static_cast<float>(b[2] / 1000.0)
            });
        }
    }
}

void append_entity_marker(const goldsrc::map::Entity& entity, std::vector<float>& output) {
    const auto* origin = entity.find_property("origin");
    if (!origin) return;
    std::istringstream stream(*origin);
    float x = 0, y = 0, z = 0;
    if (!(stream >> x >> y >> z) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return;
    const std::vector<float> marker = {
        x-8,y,z, x+8,y,z,
        x,y-8,z, x,y+8,z,
        x,y,z-8, x,y,z+8
    };
    output.insert(output.end(), marker.begin(), marker.end());
}


void refresh_selection_wireframe() {
    g_selected_wireframe.clear();
    for (const auto& item : g_selected_brushes) {
        if (item.first >= g_document.entities.size() || item.second >= g_document.entities[item.first].brushes.size()) continue;
        std::vector<float> part;
        build_wireframe_for(g_mesh, part, true, item.first, item.second);
        g_selected_wireframe.insert(g_selected_wireframe.end(), part.begin(), part.end());
    }
}
void clear_brush_selection() {
    g_active_vertex_edit = {};
    g_selected_brushes.clear();
    g_selected_entity = g_selected_brush = g_selected_face = std::numeric_limits<std::size_t>::max();
    g_selected_wireframe.clear();
}
void select_brush(std::size_t entity, std::size_t brush, bool additive) {
    g_active_vertex_edit = {};
    if (g_viewport) g_viewport->clear_selected_face();
    const auto key = std::make_pair(entity, brush);
    if (!additive) g_selected_brushes.clear();
    auto it = std::find(g_selected_brushes.begin(), g_selected_brushes.end(), key);
    if (additive && it != g_selected_brushes.end()) g_selected_brushes.erase(it);
    else if (it == g_selected_brushes.end()) g_selected_brushes.push_back(key);
    if (g_selected_brushes.empty()) {
        g_selected_entity = g_selected_brush = g_selected_face = std::numeric_limits<std::size_t>::max();
    } else {
        g_selected_entity = g_selected_brushes.back().first;
        g_selected_brush = g_selected_brushes.back().second;
        g_selected_face = std::numeric_limits<std::size_t>::max();
    }
    refresh_selection_wireframe();
}

void build_wireframe(const goldsrc::renderer::Mesh& mesh) {
    build_wireframe_for(mesh, g_wireframe);
    std::vector<float> entity_markers;
    if (g_map_editable) {
        for (const auto& entity : g_document.entities) {
            append_entity_marker(entity, g_wireframe);
            append_entity_marker(entity, entity_markers);
        }
    }
    if (g_viewport) g_viewport->set_entity_markers(entity_markers);
}

bool rebuild_edited_map(std::string& error);

bool copy_bytes(JNIEnv* env, jbyteArray array, std::vector<std::uint8_t>& out) {
    if (!array) return false;
    const jsize length = env->GetArrayLength(array);
    if (length <= 0) return false;
    out.resize(static_cast<std::size_t>(length));
    env->GetByteArrayRegion(array, 0, length, reinterpret_cast<jbyte*>(out.data()));
    return !env->ExceptionCheck();
}
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeInitialize(JNIEnv* env, jobject) {
    g_viewport = std::make_unique<goldsrc::android_viewport::GlesViewport>();
    std::string error;
    if (!g_viewport->initialize(error)) {
        g_viewport.reset();
        return env->NewStringUTF(error.c_str());
    }
    g_viewport->set_show_transparent_entities(g_show_transparent_entities);
    const auto demo = make_demo_mesh();
    if (!g_viewport->upload(demo,error)) {
        g_viewport.reset();
        return env->NewStringUTF(error.c_str());
    }
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeNewMap(JNIEnv* env, jobject) {
    if (!g_viewport) return env->NewStringUTF("OpenGL viewport is not initialized");

    goldsrc::map::Document document;
    goldsrc::map::Entity world;
    world.set_property("classname", "worldspawn");
    document.entities.push_back(std::move(world));

    goldsrc::renderer::Mesh mesh;
    std::string error;
    if (!g_viewport->upload(mesh, error)) return env->NewStringUTF(error.c_str());

    g_document = std::move(document);
    g_mesh = std::move(mesh);
    g_undo_stack.clear();
    g_redo_stack.clear();
    g_map_editable = true;
    g_selected_entity = std::numeric_limits<std::size_t>::max();
    g_selected_brush = std::numeric_limits<std::size_t>::max();
    g_selected_brushes.clear();
    g_brush_clipboard.clear(); g_clipboard_offset = 16.0f;
    g_selected_wireframe.clear();
    g_wireframe.clear();

    g_camera.position = {256.0f, -256.0f, 192.0f};
    g_camera.target = {0.0f, 0.0f, 0.0f};
    g_camera.up = {0.0f, 0.0f, 1.0f};
    g_camera.near_clip = 0.1f;
    g_camera.far_clip = 8192.0f;
    g_view_initialized = false;
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeLoadMap(JNIEnv* env, jobject, jbyteArray map_array,
                                                   jobjectArray wad_arrays) {
    std::vector<std::uint8_t> map_bytes;
    if (!copy_bytes(env, map_array, map_bytes))
        return env->NewStringUTF("MAP file is empty or could not be read");

    const std::string map_text(map_bytes.begin(), map_bytes.end());
    goldsrc::map::Document document;
    std::string error;
    if (!goldsrc::map::Document::parse(map_text, document, &error))
        return env->NewStringUTF(error.c_str());

    goldsrc::material::Library materials;
    const jsize wad_count = wad_arrays ? env->GetArrayLength(wad_arrays) : 0;
    for (jsize i = 0; i < wad_count; ++i) {
        auto array = static_cast<jbyteArray>(env->GetObjectArrayElement(wad_arrays, i));
        std::vector<std::uint8_t> bytes;
        const bool copied = copy_bytes(env, array, bytes);
        env->DeleteLocalRef(array);
        if (!copied) return env->NewStringUTF("A selected WAD file is empty or unreadable");
        goldsrc::material::Error material_error;
        if (!materials.add_wad("WAD " + std::to_string(i + 1), bytes, &material_error))
            return env->NewStringUTF(material_error.message.c_str());
    }

    goldsrc::renderer::Mesh mesh;
    goldsrc::renderer::Error render_error;
    if (!goldsrc::renderer::build_map_mesh(document, materials, mesh, &render_error))
        return env->NewStringUTF(render_error.message.c_str());
    if (!g_viewport) return env->NewStringUTF("OpenGL viewport is not initialized");
    if (!g_viewport->upload(mesh, error)) return env->NewStringUTF(error.c_str());

    g_materials = std::move(materials);
    g_document = std::move(document);
    g_undo_stack.clear();
    g_redo_stack.clear();
    g_map_editable = true;
    g_mesh = mesh;
    g_selected_entity = std::numeric_limits<std::size_t>::max();
    g_selected_brush = std::numeric_limits<std::size_t>::max();
    g_selected_face = std::numeric_limits<std::size_t>::max();
    g_selected_brushes.clear();
    g_brush_clipboard.clear(); g_clipboard_offset = 16.0f;
    g_selected_wireframe.clear();
    build_wireframe(mesh);

    if (mesh.vertices.empty()) return env->NewStringUTF("MAP contains no renderable brush geometry");
    goldsrc::map::Vec3 minimum = mesh.vertices.front().position;
    goldsrc::map::Vec3 maximum = minimum;
    for (const auto& vertex : mesh.vertices) {
        minimum.x = std::min(minimum.x, vertex.position.x);
        minimum.y = std::min(minimum.y, vertex.position.y);
        minimum.z = std::min(minimum.z, vertex.position.z);
        maximum.x = std::max(maximum.x, vertex.position.x);
        maximum.y = std::max(maximum.y, vertex.position.y);
        maximum.z = std::max(maximum.z, vertex.position.z);
    }
    const goldsrc::renderer::Vec3 center{
        (minimum.x + maximum.x) * 0.5f,
        (minimum.y + maximum.y) * 0.5f,
        (minimum.z + maximum.z) * 0.5f
    };
    const float dx = maximum.x - minimum.x;
    const float dy = maximum.y - minimum.y;
    const float dz = maximum.z - minimum.z;
    const float radius = std::max(64.0f, std::sqrt(dx*dx + dy*dy + dz*dz) * 0.5f);
    g_camera.target = center;
    g_view_initialized = false;
    g_camera.position = {center.x + radius * 1.8f,
                         center.y - radius * 1.8f,
                         center.z + radius * 1.35f};
    g_camera.up = {0.0f, 0.0f, 1.0f};
    g_camera.near_clip = std::max(0.1f, radius / 1000.0f);
    g_camera.far_clip = std::max(8192.0f, radius * 12.0f);
    return nullptr;
}


extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeLoadBsp(JNIEnv* env, jobject, jbyteArray bsp_array, jobjectArray wad_arrays) {
    std::vector<std::uint8_t> bytes;
    if (!copy_bytes(env, bsp_array, bytes))
        return env->NewStringUTF("BSP file is empty or could not be read");
    goldsrc::bsp::Document document;
    goldsrc::bsp::Error bsp_error;
    if (!goldsrc::bsp::Document::parse(bytes, document, &bsp_error))
        return env->NewStringUTF(bsp_error.message.c_str());
    goldsrc::material::Library materials;
    const jsize wad_count = wad_arrays ? env->GetArrayLength(wad_arrays) : 0;
    for (jsize i = 0; i < wad_count; ++i) {
        auto array = static_cast<jbyteArray>(env->GetObjectArrayElement(wad_arrays, i));
        std::vector<std::uint8_t> wad_bytes;
        const bool copied = copy_bytes(env, array, wad_bytes);
        env->DeleteLocalRef(array);
        if (!copied) return env->NewStringUTF("所选 WAD 文件为空或无法读取");
        goldsrc::material::Error material_error;
        if (!materials.add_wad("WAD " + std::to_string(i + 1), wad_bytes, &material_error))
            return env->NewStringUTF(material_error.message.c_str());
    }
    goldsrc::renderer::Mesh mesh;
    goldsrc::renderer::Error render_error;
    if (!goldsrc::renderer::decompile_bsp(document, mesh, &render_error, &materials))
        return env->NewStringUTF(render_error.message.c_str());
    if (!g_viewport) return env->NewStringUTF("OpenGL viewport is not initialized");
    std::string error;
    if (!g_viewport->upload(mesh, error)) return env->NewStringUTF(error.c_str());
    g_mesh = std::move(mesh);
    g_materials = std::move(materials);
    g_map_editable = false;
    g_document = {};
    g_undo_stack.clear();
    g_redo_stack.clear();
    g_selected_entity = std::numeric_limits<std::size_t>::max();
    g_selected_brush = std::numeric_limits<std::size_t>::max();
    g_selected_brushes.clear();
    g_selected_wireframe.clear();
    build_wireframe(g_mesh);
    goldsrc::map::Vec3 minimum = g_mesh.vertices.front().position;
    goldsrc::map::Vec3 maximum = minimum;
    for (const auto& vertex : g_mesh.vertices) {
        minimum.x = std::min(minimum.x, vertex.position.x);
        minimum.y = std::min(minimum.y, vertex.position.y);
        minimum.z = std::min(minimum.z, vertex.position.z);
        maximum.x = std::max(maximum.x, vertex.position.x);
        maximum.y = std::max(maximum.y, vertex.position.y);
        maximum.z = std::max(maximum.z, vertex.position.z);
    }
    const goldsrc::renderer::Vec3 center{
        (minimum.x + maximum.x) * 0.5f,
        (minimum.y + maximum.y) * 0.5f,
        (minimum.z + maximum.z) * 0.5f
    };
    const float dx = maximum.x-minimum.x, dy = maximum.y-minimum.y, dz = maximum.z-minimum.z;
    const float radius = std::max(64.0f, std::sqrt(dx*dx+dy*dy+dz*dz)*0.5f);
    g_camera.target = center;
    g_view_initialized = false;
    g_camera.position = {center.x+radius*1.8f, center.y-radius*1.8f, center.z+radius*1.35f};
    g_camera.up = {0,0,1};
    g_camera.near_clip = std::max(0.1f, radius/1000.0f);
    g_camera.far_clip = std::max(8192.0f, radius*12.0f);
    return nullptr;
}


extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetTextureNames(JNIEnv* env, jobject) {
    const auto names = g_materials.texture_names();
    std::string output;
    for (const auto& name : names) output += name + "\n";
    return env->NewStringUTF(output.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetTextureSources(JNIEnv* env, jobject) {
    std::string output;
    for (std::size_t archive = 0; archive < g_materials.archive_count(); ++archive) {
        for (const auto& name : g_materials.texture_names(archive))
            output += name + "\t" + std::to_string(archive) + "\n";
    }
    return env->NewStringUTF(output.c_str());
}

extern "C" JNIEXPORT jintArray JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetTexturePreviewFromArchive(JNIEnv* env, jobject, jstring texture_name, jint archive_index) {
    if (!texture_name || archive_index < 0) return nullptr;
    const char* raw = env->GetStringUTFChars(texture_name, nullptr);
    if (!raw) return nullptr;
    const std::string name(raw);
    env->ReleaseStringUTFChars(texture_name, raw);
    goldsrc::wad::Texture texture;
    goldsrc::material::Error error;
    if (!g_materials.resolve_texture(name, static_cast<std::size_t>(archive_index), texture, &error) ||
        texture.width == 0 || texture.height == 0 || texture.width > 1024 || texture.height > 1024 ||
        texture.indexed_pixels.size() < static_cast<std::size_t>(texture.width) * texture.height ||
        texture.palette_rgb.size() < 768) return nullptr;
    const std::size_t count = static_cast<std::size_t>(texture.width) * texture.height;
    jintArray result = env->NewIntArray(static_cast<jsize>(count + 2));
    if (!result) return nullptr;
    std::vector<jint> pixels(count + 2);
    pixels[0] = static_cast<jint>(texture.width); pixels[1] = static_cast<jint>(texture.height);
    const bool masked = !name.empty() && name[0] == '{';
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = texture.indexed_pixels[i]; const std::size_t p = static_cast<std::size_t>(index) * 3;
        const std::uint8_t alpha = masked && index == 255 ? 0 : 255;
        pixels[i+2] = static_cast<jint>((static_cast<std::uint32_t>(alpha)<<24) |
            (static_cast<std::uint32_t>(texture.palette_rgb[p])<<16) |
            (static_cast<std::uint32_t>(texture.palette_rgb[p+1])<<8) |
            static_cast<std::uint32_t>(texture.palette_rgb[p+2]));
    }
    env->SetIntArrayRegion(result,0,static_cast<jsize>(pixels.size()),pixels.data());
    return result;
}

extern "C" JNIEXPORT jintArray JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetTexturePreview(JNIEnv* env, jobject, jstring texture_name) {
    if (!texture_name) return nullptr;
    const char* raw = env->GetStringUTFChars(texture_name, nullptr);
    if (!raw) return nullptr;
    const std::string name(raw);
    env->ReleaseStringUTFChars(texture_name, raw);
    goldsrc::wad::Texture texture;
    goldsrc::material::Error error;
    if (!g_materials.resolve_texture(name, texture, &error) ||
        texture.width == 0 || texture.height == 0 ||
        texture.width > 1024 || texture.height > 1024 ||
        texture.indexed_pixels.size() < static_cast<std::size_t>(texture.width) * texture.height ||
        texture.palette_rgb.size() < 768) return nullptr;
    const std::size_t pixel_count = static_cast<std::size_t>(texture.width) * texture.height;
    jintArray result = env->NewIntArray(static_cast<jsize>(pixel_count + 2));
    if (!result) return nullptr;
    std::vector<jint> pixels(pixel_count + 2);
    pixels[0] = static_cast<jint>(texture.width);
    pixels[1] = static_cast<jint>(texture.height);
    const bool masked = !name.empty() && name[0] == '{';
    for (std::size_t i = 0; i < pixel_count; ++i) {
        const std::uint8_t index = texture.indexed_pixels[i];
        const std::size_t p = static_cast<std::size_t>(index) * 3;
        const std::uint8_t alpha = masked && index == 255 ? 0 : 255;
        pixels[i + 2] = static_cast<jint>((static_cast<std::uint32_t>(alpha) << 24) |
            (static_cast<std::uint32_t>(texture.palette_rgb[p]) << 16) |
            (static_cast<std::uint32_t>(texture.palette_rgb[p + 1]) << 8) |
            static_cast<std::uint32_t>(texture.palette_rgb[p + 2]));
    }
    env->SetIntArrayRegion(result, 0, static_cast<jsize>(pixels.size()), pixels.data());
    return result;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeApplyTextureToSelectedFace(JNIEnv* env, jobject, jstring texture_name) {
    if (!g_map_editable) return env->NewStringUTF("BSP 导入内容为只读，不能修改贴图。");
    if (!texture_name) return env->NewStringUTF("请选择一个纹理。");
    if (g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size())
        return env->NewStringUTF("请先在二维视图中选中一个实体块表面。");
    auto& brush = g_document.entities[g_selected_entity].brushes[g_selected_brush];
    if (g_selected_face >= brush.faces.size())
        return env->NewStringUTF("尚未选中具体表面；请在二维视图中点选实体块表面。");
    const char* raw = env->GetStringUTFChars(texture_name, nullptr);
    if (!raw) return env->NewStringUTF("无法读取纹理名称。");
    const std::string name(raw);
    env->ReleaseStringUTFChars(texture_name, raw);
    goldsrc::wad::Texture decoded;
    goldsrc::material::Error material_error;
    if (!g_materials.resolve_texture(name, decoded, &material_error))
        return env->NewStringUTF(material_error.message.c_str());
    const auto entity_index = g_selected_entity;
    const auto brush_index = g_selected_brush;
    const auto face_index = g_selected_face;
    push_undo_state();
    brush.faces[face_index].texture = name;
    std::string error;
    if (!rebuild_edited_map(error)) return env->NewStringUTF(error.c_str());
    g_selected_entity = entity_index;
    g_selected_brush = brush_index;
    g_selected_face = face_index;
    if (g_viewport) g_viewport->set_selected_face(entity_index, brush_index, face_index);
    build_wireframe_for(g_mesh, g_selected_wireframe, true, entity_index, brush_index);
    return nullptr;
}


extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeSetSelectedFaceSpecial(JNIEnv* env, jobject, jstring texture_name) {
    if (!g_map_editable) return env->NewStringUTF("BSP 导入内容为只读，不能修改表面。");
    if (!texture_name || g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size() ||
        g_selected_face >= g_document.entities[g_selected_entity].brushes[g_selected_brush].faces.size())
        return env->NewStringUTF("请先在 3D 或二维视图中选中一个具体表面。");
    const char* raw = env->GetStringUTFChars(texture_name, nullptr);
    if (!raw) return env->NewStringUTF("无法读取表面纹理名称。");
    const std::string name(raw);
    env->ReleaseStringUTFChars(texture_name, raw);
    if (name != "NULL" && name != "sky") return env->NewStringUTF("不支持的特殊表面类型。");
    const auto ei=g_selected_entity, bi=g_selected_brush, fi=g_selected_face;
    const auto before=g_document; const auto undo_size=g_undo_stack.size();
    push_undo_state();
    g_document.entities[ei].brushes[bi].faces[fi].texture=name;
    std::string error;
    if (!rebuild_edited_map(error)) {
        g_document=before; g_undo_stack.resize(undo_size);
        std::string ignored; rebuild_edited_map(ignored);
        return env->NewStringUTF(error.c_str());
    }
    g_selected_entity=ei; g_selected_brush=bi; g_selected_face=fi;
    if (g_viewport) g_viewport->set_selected_face(ei,bi,fi);
    build_wireframe_for(g_mesh,g_selected_wireframe,true,ei,bi);
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeCreateSkybox(JNIEnv* env, jobject, jfloat size, jstring sky_name) {
    if (!g_map_editable) return env->NewStringUTF("请先新建或打开 MAP；BSP 导入内容为只读。");
    if (!std::isfinite(size) || size<512.0f || size>32768.0f)
        return env->NewStringUTF("天空盒尺寸必须在 512 到 32768 单位之间。");
    if (!sky_name) return env->NewStringUTF("请输入天空盒名称。");
    const char* raw=env->GetStringUTFChars(sky_name,nullptr);
    if (!raw) return env->NewStringUTF("无法读取天空盒名称。");
    const std::string sky(raw); env->ReleaseStringUTFChars(sky_name,raw);
    if (sky.empty() || sky.size()>32 || !std::all_of(sky.begin(),sky.end(),[](unsigned char c){return std::isalnum(c)||c=='_'||c=='-';}))
        return env->NewStringUTF("天空盒名称只能包含字母、数字、下划线和连字符。");
    const float a=size*.5f,x0=-a,x1=a,y0=-a,y1=a,z0=-a,z1=a;
    const goldsrc::map::Vec3 p[6][3]={
        {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}},{{x0,y0,z0},{x0,y0,z1},{x0,y1,z1}},
        {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1}},{{x0,y0,z0},{x1,y0,z0},{x1,y0,z1}},
        {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1}},{{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}
    };
    goldsrc::map::Brush brush;
    for(int i=0;i<6;++i){goldsrc::map::Face f;f.points[0]=p[i][0];f.points[1]=p[i][1];f.points[2]=p[i][2];f.texture="sky";f.scale_u=1;f.scale_v=1;brush.faces.push_back(std::move(f));}
    const auto before=g_document; const auto undo_size=g_undo_stack.size();
    push_undo_state();
    std::size_t world=g_document.entities.size();
    for(std::size_t i=0;i<g_document.entities.size();++i){const auto*c=g_document.entities[i].find_property("classname");if(c&&*c=="worldspawn"){world=i;break;}}
    if(world==g_document.entities.size()){goldsrc::map::Entity e;e.set_property("classname","worldspawn");g_document.entities.insert(g_document.entities.begin(),std::move(e));world=0;}
    g_document.entities[world].set_property("skyname",sky);
    g_document.entities[world].brushes.push_back(std::move(brush));
    std::string error;
    if(!rebuild_edited_map(error)){g_document=before;g_undo_stack.resize(undo_size);std::string ignored;rebuild_edited_map(ignored);return env->NewStringUTF(error.c_str());}
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeMountWads(JNIEnv* env, jobject, jobjectArray wad_arrays) {
    if (!wad_arrays || env->GetArrayLength(wad_arrays) == 0)
        return env->NewStringUTF("没有选择 WAD 文件。");
    auto materials = g_materials;
    const jsize count = env->GetArrayLength(wad_arrays);
    for (jsize i = 0; i < count; ++i) {
        auto array = static_cast<jbyteArray>(env->GetObjectArrayElement(wad_arrays, i));
        std::vector<std::uint8_t> bytes;
        const bool copied = copy_bytes(env, array, bytes);
        env->DeleteLocalRef(array);
        if (!copied) return env->NewStringUTF("WAD 文件为空或无法读取。");
        goldsrc::material::Error material_error;
        if (!materials.add_wad("WAD " + std::to_string(materials.archive_count() + 1), bytes, &material_error))
            return env->NewStringUTF(material_error.message.c_str());
    }
    if (g_map_editable) {
        goldsrc::renderer::Mesh mesh;
        goldsrc::renderer::Error render_error;
        if (!goldsrc::renderer::build_map_mesh(g_document, materials, mesh, &render_error))
            return env->NewStringUTF(render_error.message.c_str());
        std::string error;
        if (!g_viewport || !g_viewport->upload(mesh, error)) return env->NewStringUTF(error.c_str());
        g_materials = std::move(materials);
        g_mesh = std::move(mesh);
        build_wireframe(g_mesh);
        g_selected_face = std::numeric_limits<std::size_t>::max();
    } else {
        g_materials = std::move(materials);
    }
    return nullptr;
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetWireframe(JNIEnv* env, jobject) {
    const jsize count = static_cast<jsize>(g_wireframe.size());
    jfloatArray result = env->NewFloatArray(count);
    if (result && count > 0)
        env->SetFloatArrayRegion(result, 0, count, g_wireframe.data());
    return result;
}


extern "C" JNIEXPORT jlong JNICALL
Java_com_goldsrcstudio_MainActivity_nativePickOrthographic(JNIEnv*, jobject, jint view,
                                                             jfloat world_h, jfloat world_v, jboolean additive) {
    if (g_mesh.vertices.empty() || view < 0 || view > 2 ||
        !std::isfinite(world_h) || !std::isfinite(world_v)) return static_cast<jlong>(-1);
    float min_x = g_mesh.vertices.front().position.x;
    float max_x = min_x;
    float min_y = g_mesh.vertices.front().position.y;
    float max_y = min_y;
    float min_z = g_mesh.vertices.front().position.z;
    float max_z = min_z;
    for (const auto& vertex : g_mesh.vertices) {
        min_x = std::min(min_x, vertex.position.x); max_x = std::max(max_x, vertex.position.x);
        min_y = std::min(min_y, vertex.position.y); max_y = std::max(max_y, vertex.position.y);
        min_z = std::min(min_z, vertex.position.z); max_z = std::max(max_z, vertex.position.z);
    }
    const float span = std::max({max_x-min_x, max_y-min_y, max_z-min_z, 1024.0f}) + 4096.0f;
    goldsrc::renderer::Ray ray;
    if (view == 0) ray = {{world_h, world_v, max_z + span}, {0,0,-1}};
    else if (view == 1) ray = {{world_h, max_y + span, world_v}, {0,-1,0}};
    else ray = {{max_x + span, world_h, world_v}, {-1,0,0}};
    goldsrc::renderer::PickHit hit;
    goldsrc::renderer::ViewportError error;
    bool picked = false;
    // Keep the active brush on top while editing overlapping geometry.
    if (g_selected_entity < g_document.entities.size() &&
        g_selected_brush < g_document.entities[g_selected_entity].brushes.size()) {
        auto selected_mesh = g_mesh;
        selected_mesh.faces.erase(std::remove_if(selected_mesh.faces.begin(), selected_mesh.faces.end(),
            [](const goldsrc::renderer::RenderFace& face) {
                return face.entity_index != g_selected_entity || face.brush_index != g_selected_brush;
            }), selected_mesh.faces.end());
        picked = !selected_mesh.faces.empty() &&
                 goldsrc::renderer::pick_mesh(selected_mesh, ray, hit, &error) && hit.hit;
        if (picked) {
            // The selected-only mesh keeps the original index buffer and face metadata.
            const auto selected_face = std::find_if(g_mesh.faces.begin(), g_mesh.faces.end(),
                [&](const goldsrc::renderer::RenderFace& face) {
                    return face.entity_index == g_selected_entity && face.brush_index == g_selected_brush &&
                           face.face_index == selected_mesh.faces[hit.face_index].face_index;
                });
            if (selected_face != g_mesh.faces.end())
                hit.face_index = static_cast<std::size_t>(std::distance(g_mesh.faces.begin(), selected_face));
            else picked = false;
        }
    }
    if (!picked)
        picked = goldsrc::renderer::pick_mesh(g_mesh, ray, hit, &error) && hit.hit;
    if (!picked || !hit.hit || hit.face_index >= g_mesh.faces.size()) {
        if (additive != JNI_TRUE) clear_brush_selection();
        return static_cast<jlong>(-1);
    }
    const auto& face = g_mesh.faces[hit.face_index];
    select_brush(face.entity_index, face.brush_index, additive == JNI_TRUE);
    if (g_selected_entity == face.entity_index && g_selected_brush == face.brush_index) {
        g_selected_face = face.face_index;
        if (g_viewport) g_viewport->set_selected_face(g_selected_entity, g_selected_brush, g_selected_face);
    }
    if (g_selected_brushes.empty()) return static_cast<jlong>(-1);
    return static_cast<jlong>((static_cast<std::uint64_t>(g_selected_entity & 0xffffffffu) << 32) |
                              static_cast<std::uint64_t>(g_selected_brush & 0xffffffffu));
}


extern "C" JNIEXPORT jint JNICALL
Java_com_goldsrcstudio_MainActivity_nativeSelectOrthographicBox(JNIEnv*, jobject, jint view,
        jfloat h0, jfloat v0, jfloat h1, jfloat v1, jboolean additive) {
    if (view < 0 || view > 2 || !std::isfinite(h0) || !std::isfinite(v0) ||
        !std::isfinite(h1) || !std::isfinite(v1)) return 0;
    const float lo_h=std::min(h0,h1), hi_h=std::max(h0,h1);
    const float lo_v=std::min(v0,v1), hi_v=std::max(v0,v1);
    if (additive != JNI_TRUE) clear_brush_selection();
    for (std::size_t ei=0; ei<g_document.entities.size(); ++ei) {
        const auto& entity=g_document.entities[ei];
        for (std::size_t bi=0; bi<entity.brushes.size(); ++bi) {
            float min_h=std::numeric_limits<float>::infinity(), max_h=-min_h;
            float min_v=min_h, max_v=-min_h; bool any=false;
            for (const auto& face:entity.brushes[bi].faces) for (const auto& p:face.points) {
                const float h=view==2?p.y:p.x, v=view==0?p.y:p.z;
                min_h=std::min(min_h,h); max_h=std::max(max_h,h);
                min_v=std::min(min_v,v); max_v=std::max(max_v,v); any=true;
            }
            if (any && max_h>=lo_h && min_h<=hi_h && max_v>=lo_v && min_v<=hi_v) {
                const auto key=std::make_pair(ei,bi);
                if (std::find(g_selected_brushes.begin(),g_selected_brushes.end(),key)==g_selected_brushes.end())
                    g_selected_brushes.push_back(key);
            }
        }
    }
    if (!g_selected_brushes.empty()) {
        g_selected_entity=g_selected_brushes.back().first;
        g_selected_brush=g_selected_brushes.back().second;
        g_selected_face=std::numeric_limits<std::size_t>::max();
    }
    refresh_selection_wireframe();
    return static_cast<jint>(g_selected_brushes.size());
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_goldsrcstudio_MainActivity_nativePick3D(JNIEnv*, jobject, jfloat x, jfloat y, jboolean additive) {
    goldsrc::renderer::Ray ray; goldsrc::renderer::PickHit hit; goldsrc::renderer::ViewportError error;
    const bool ray_ok=goldsrc::renderer::make_screen_ray(g_camera,
        static_cast<std::uint32_t>(std::max(1,g_viewport_width)),
        static_cast<std::uint32_t>(std::max(1,g_viewport_height)),x,y,ray,&error);
    const bool hit_ok=ray_ok && goldsrc::renderer::pick_mesh(g_mesh,ray,hit,&error) &&
        hit.hit && hit.face_index<g_mesh.faces.size();
    if (!hit_ok) { if (additive!=JNI_TRUE) clear_brush_selection(); return -1; }
    const auto& face=g_mesh.faces[hit.face_index];
    if (face.entity_index>=g_document.entities.size() ||
        face.brush_index>=g_document.entities[face.entity_index].brushes.size()) return -1;
    select_brush(face.entity_index,face.brush_index,additive==JNI_TRUE);
    if (g_selected_entity==face.entity_index && g_selected_brush==face.brush_index) {
        g_selected_face=face.face_index;
        if (g_viewport) g_viewport->set_selected_face(g_selected_entity,g_selected_brush,g_selected_face);
    }
    if (g_selected_brushes.empty()) return -1;
    return static_cast<jlong>((static_cast<std::uint64_t>(g_selected_entity & 0xffffffffu)<<32) |
                              static_cast<std::uint64_t>(g_selected_brush & 0xffffffffu));
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetSelectedWireframe(JNIEnv* env, jobject) {
    const jsize count = static_cast<jsize>(g_selected_wireframe.size());
    jfloatArray result = env->NewFloatArray(count);
    if (result && count > 0)
        env->SetFloatArrayRegion(result, 0, count, g_selected_wireframe.data());
    return result;
}


extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetSelectedBrushBounds(JNIEnv* env, jobject, jint view) {
    if (view < 0 || view > 2) return env->NewFloatArray(0);
    std::vector<float> bounds;
    for (const auto& item : g_selected_brushes) {
        if (item.first >= g_document.entities.size() ||
            item.second >= g_document.entities[item.first].brushes.size()) continue;
        float min_h=std::numeric_limits<float>::infinity(), max_h=-min_h;
        float min_v=min_h, max_v=-min_h; bool any=false;
        for (const auto& face : g_document.entities[item.first].brushes[item.second].faces)
            for (const auto& p : face.points) {
                const float h=view==2?p.y:p.x, v=view==0?p.y:p.z;
                min_h=std::min(min_h,h); max_h=std::max(max_h,h);
                min_v=std::min(min_v,v); max_v=std::max(max_v,v); any=true;
            }
        if (any) bounds.insert(bounds.end(),{min_h,max_h,min_v,max_v});
    }
    jfloatArray result=env->NewFloatArray(static_cast<jsize>(bounds.size()));
    if (result && !bounds.empty()) env->SetFloatArrayRegion(result,0,static_cast<jsize>(bounds.size()),bounds.data());
    return result;
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetSelectedBrushVertices(JNIEnv* env, jobject, jint view) {
    if (view < 0 || view > 2 || g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size())
        return env->NewFloatArray(0);
    using ProjectKey = std::pair<std::int64_t, std::int64_t>;
    struct Candidate { goldsrc::map::Vec3 point; float depth; };
    std::map<ProjectKey, Candidate> projected;
    for (const auto& face : g_mesh.faces) {
        if (face.entity_index != g_selected_entity || face.brush_index != g_selected_brush) continue;
        const std::uint64_t end = static_cast<std::uint64_t>(face.first_index) + face.index_count;
        if (face.index_count % 3 != 0 || end > g_mesh.indices.size()) continue;
        for (std::uint32_t i = 0; i < face.index_count; ++i) {
            const auto index = g_mesh.indices[face.first_index + i];
            if (index >= g_mesh.vertices.size()) continue;
            const auto& p = g_mesh.vertices[index].position;
            const float h = view == 2 ? p.y : p.x;
            const float v = view == 0 ? p.y : p.z;
            const float depth = view == 0 ? p.z : (view == 1 ? p.y : p.x);
            const ProjectKey key{static_cast<std::int64_t>(std::llround(h * 1000.0f)),
                                 static_cast<std::int64_t>(std::llround(v * 1000.0f))};
            auto it = projected.find(key);
            if (it == projected.end() || depth > it->second.depth)
                projected[key] = {{p.x, p.y, p.z}, depth};
        }
    }
    if (projected.size() < 3) return env->NewFloatArray(0);
    float center_h = 0.0f, center_v = 0.0f;
    for (const auto& item : projected) {
        center_h += view == 2 ? item.second.point.y : item.second.point.x;
        center_v += view == 0 ? item.second.point.y : item.second.point.z;
    }
    center_h /= static_cast<float>(projected.size());
    center_v /= static_cast<float>(projected.size());
    std::vector<Candidate> corners;
    for (const auto& item : projected) corners.push_back(item.second);
    std::sort(corners.begin(), corners.end(), [&](const Candidate& a, const Candidate& b) {
        const float ah = (view == 2 ? a.point.y : a.point.x) - center_h;
        const float av = (view == 0 ? a.point.y : a.point.z) - center_v;
        const float bh = (view == 2 ? b.point.y : b.point.x) - center_h;
        const float bv = (view == 0 ? b.point.y : b.point.z) - center_v;
        return std::atan2(av, ah) < std::atan2(bv, bh);
    });
    std::vector<jfloat> values;
    values.reserve(corners.size() * 3);
    for (const auto& corner : corners) {
        values.push_back(corner.point.x);
        values.push_back(corner.point.y);
        values.push_back(corner.point.z);
    }
    jfloatArray result = env->NewFloatArray(static_cast<jsize>(values.size()));
    if (result && !values.empty())
        env->SetFloatArrayRegion(result, 0, static_cast<jsize>(values.size()), values.data());
    return result;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeMoveSelectedBrushVertex(JNIEnv* env, jobject, jint view,
        jfloat vertex_x, jfloat vertex_y, jfloat vertex_z, jfloat delta_h, jfloat delta_v,
        jboolean begin_move) {
    if (!g_map_editable) return env->NewStringUTF("BSP 导入内容为只读，不能编辑顶点。");
    if (view < 0 || view > 2 || !std::isfinite(vertex_x) || !std::isfinite(vertex_y) ||
        !std::isfinite(vertex_z) || !std::isfinite(delta_h) || !std::isfinite(delta_v))
        return env->NewStringUTF("顶点移动参数无效。");
    if (g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size())
        return env->NewStringUTF("请先选择一个实体块。");

    goldsrc::map::Vec3 delta{};
    if (view == 0) { delta.x = delta_h; delta.y = delta_v; }
    else if (view == 1) { delta.x = delta_h; delta.z = delta_v; }
    else { delta.y = delta_h; delta.z = delta_v; }
    if (std::fabs(delta.x) + std::fabs(delta.y) + std::fabs(delta.z) < 1e-6f)
        return nullptr;

    auto& brush = g_document.entities[g_selected_entity].brushes[g_selected_brush];
    goldsrc::geometry::BrushMesh topology;
    goldsrc::geometry::Error geometry_error;
    if (!goldsrc::geometry::build_convex_brush(brush, topology, &geometry_error))
        return env->NewStringUTF(geometry_error.message.c_str());
    if (topology.faces.size() != brush.faces.size())
        return env->NewStringUTF("实体块拓扑与面数据不一致，无法安全调整顶点。");

    if (begin_move == JNI_TRUE) g_active_vertex_edit = {};
    const goldsrc::map::Vec3 target{vertex_x, vertex_y, vertex_z};
    auto projected_h = [&](const goldsrc::map::Vec3& p) { return view == 2 ? p.y : p.x; };
    auto projected_v = [&](const goldsrc::map::Vec3& p) { return view == 0 ? p.y : p.z; };

    // Resolve the 2D handle by its projected position. A handle represents
    // the pair of vertices along the orthographic view's depth axis, so the
    // depth coordinate from a rendered mesh vertex is not a stable identity.
    constexpr float projection_epsilon = 0.5f;
    std::vector<std::size_t> paired_vertices;
    const bool continuing_edit = begin_move != JNI_TRUE &&
        g_active_vertex_edit.active &&
        g_active_vertex_edit.entity == g_selected_entity &&
        g_active_vertex_edit.brush == g_selected_brush &&
        g_active_vertex_edit.view == view;

    if (continuing_edit) {
        // Keep the same physical edge while the brush is rebuilt after every
        // pointer update. Resolve saved endpoints against fresh intersections.
        for (std::size_t endpoint_index = 0; endpoint_index < g_active_vertex_edit.endpoint_count; ++endpoint_index) {
            const auto& endpoint = g_active_vertex_edit.endpoints[endpoint_index];
            std::size_t nearest = topology.vertices.size();
            float nearest_distance = 2.0f * 2.0f;
            for (std::size_t i = 0; i < topology.vertices.size(); ++i) {
                const auto& p = topology.vertices[i];
                const float dx = p.x - endpoint.x;
                const float dy = p.y - endpoint.y;
                const float dz = p.z - endpoint.z;
                const float distance = dx*dx + dy*dy + dz*dz;
                if (distance < nearest_distance) {
                    nearest_distance = distance;
                    nearest = i;
                }
            }
            if (nearest == topology.vertices.size() ||
                std::find(paired_vertices.begin(), paired_vertices.end(), nearest) != paired_vertices.end()) {
                paired_vertices.clear();
                break;
            }
            paired_vertices.push_back(nearest);
        }
    } else {
        const float target_h = projected_h(target);
        const float target_v = projected_v(target);
        std::size_t target_index = topology.vertices.size();
        float best_projected_distance = 1.5f * 1.5f;
        for (std::size_t i = 0; i < topology.vertices.size(); ++i) {
            const auto& p = topology.vertices[i];
            const float dh = projected_h(p) - target_h;
            const float dv = projected_v(p) - target_v;
            const float distance = dh*dh + dv*dv;
            if (distance < best_projected_distance) {
                best_projected_distance = distance;
                target_index = i;
            }
        }
        if (target_index != topology.vertices.size()) {
            const auto& anchor = topology.vertices[target_index];
            for (std::size_t i = 0; i < topology.vertices.size(); ++i) {
                const auto& p = topology.vertices[i];
                if (std::fabs(projected_h(p) - projected_h(anchor)) <= projection_epsilon &&
                    std::fabs(projected_v(p) - projected_v(anchor)) <= projection_epsilon)
                    paired_vertices.push_back(i);
            }
            // In this viewport a depth edge may no longer project to one
            // handle. In that case the picked vertex is independent and must
            // be edited alone rather than rejecting the drag.
            if (paired_vertices.size() != 2) {
                paired_vertices.clear();
                paired_vertices.push_back(target_index);
            }
        }
    }

    if (paired_vertices.empty() || paired_vertices.size() > 2) {
        g_active_vertex_edit = {};
        return env->NewStringUTF("无法定位所选顶点，请重新点选顶点。");
    }

    if (!continuing_edit) {
        g_active_vertex_edit.active = true;
        g_active_vertex_edit.entity = g_selected_entity;
        g_active_vertex_edit.brush = g_selected_brush;
        g_active_vertex_edit.view = view;
        g_active_vertex_edit.undo_recorded = false;
        g_active_vertex_edit.endpoint_count = paired_vertices.size();
        g_active_vertex_edit.endpoints[0] = topology.vertices[paired_vertices[0]];
        if (paired_vertices.size() == 2)
            g_active_vertex_edit.endpoints[1] = topology.vertices[paired_vertices[1]];
    }

    // Keep a pre-edit snapshot so the first successful drag update becomes
    // the undo point. Failed intermediate frames must not enter history.
    std::optional<goldsrc::map::Document> undo_snapshot;
    if (!g_active_vertex_edit.undo_recorded) undo_snapshot = g_document;

    std::vector<goldsrc::map::Vec3> moved_vertices = topology.vertices;
    for (const auto index : paired_vertices) {
        moved_vertices[index].x += delta.x;
        moved_vertices[index].y += delta.y;
        moved_vertices[index].z += delta.z;
    }

    const auto original_brush = brush;
    auto cross = [](const goldsrc::map::Vec3& a, const goldsrc::map::Vec3& b,
                    const goldsrc::map::Vec3& c) {
        const float ux=b.x-a.x, uy=b.y-a.y, uz=b.z-a.z;
        const float vx=c.x-a.x, vy=c.y-a.y, vz=c.z-a.z;
        return goldsrc::map::Vec3{uy*vz-uz*vy, uz*vx-ux*vz, ux*vy-uy*vx};
    };
    auto dot = [](const goldsrc::map::Vec3& a, const goldsrc::map::Vec3& b) {
        return a.x*b.x+a.y*b.y+a.z*b.z;
    };

    // Keep the original face count and polygon topology. Recalculate only the
    // planes touched by the moved edge; never fan-triangulate the source faces.
    for (std::size_t face_index = 0; face_index < topology.faces.size(); ++face_index) {
        const auto& polygon = topology.faces[face_index];
        bool affected = false;
        std::vector<goldsrc::map::Vec3> points;
        points.reserve(polygon.indices.size());
        for (const auto index : polygon.indices) {
            if (index >= moved_vertices.size()) {
                brush = original_brush;
                return env->NewStringUTF("实体块面包含无效顶点索引。");
            }
            if (std::find(paired_vertices.begin(), paired_vertices.end(), index) != paired_vertices.end())
                affected = true;
            points.push_back(moved_vertices[index]);
        }
        if (!affected) continue;
        if (points.size() < 3) {
            brush = original_brush;
            return env->NewStringUTF("所选顶点相邻表面无效。");
        }

        std::size_t ia = 0, ib = 0, ic = 0;
        goldsrc::map::Vec3 normal{};
        bool found_plane = false;
        for (std::size_t a = 0; a < points.size() && !found_plane; ++a) {
            for (std::size_t b = a + 1; b < points.size() && !found_plane; ++b) {
                for (std::size_t c = b + 1; c < points.size(); ++c) {
                    const auto n = cross(points[a], points[b], points[c]);
                    const float length2 = dot(n,n);
                    if (length2 > 1e-6f) {
                        ia=a; ib=b; ic=c; normal=n; found_plane=true; break;
                    }
                }
            }
        }
        if (!found_plane) {
            brush = original_brush;
            return env->NewStringUTF("顶点移动会使相邻表面退化。");
        }
        const float normal_length = std::sqrt(dot(normal,normal));
        for (const auto& p : points) {
            const float distance = std::fabs(dot(normal, {p.x-points[ia].x,
                p.y-points[ia].y, p.z-points[ia].z})) / normal_length;
            if (distance > 0.25f) {
                brush = original_brush;
                return env->NewStringUTF("此次移动会使相邻表面不再共面；请减小移动距离。");
            }
        }
        auto& face = brush.faces[face_index];
        face.points[0] = points[ia];
        face.points[1] = points[ib];
        face.points[2] = points[ic];
    }

    const std::size_t entity_index = g_selected_entity;
    const std::size_t brush_index = g_selected_brush;
    std::string error;
    if (!rebuild_edited_map(error)) {
        g_document.entities[entity_index].brushes[brush_index] = original_brush;
        std::string ignored;
        rebuild_edited_map(ignored);
        g_selected_entity = entity_index;
        g_selected_brush = brush_index;
        refresh_selection_wireframe();
        return env->NewStringUTF(error.c_str());
    }
    g_selected_entity = entity_index;
    g_selected_brush = brush_index;
    if (undo_snapshot.has_value()) {
        g_undo_stack.push_back(std::move(*undo_snapshot));
        if (g_undo_stack.size() > 64) g_undo_stack.erase(g_undo_stack.begin());
        g_redo_stack.clear();
        g_active_vertex_edit.undo_recorded = true;
    }
    g_active_vertex_edit.active = true;
    g_active_vertex_edit.entity = entity_index;
    g_active_vertex_edit.brush = brush_index;
    g_active_vertex_edit.view = view;
    g_active_vertex_edit.endpoint_count = paired_vertices.size();
    g_active_vertex_edit.endpoints[0] = moved_vertices[paired_vertices[0]];
    if (paired_vertices.size() == 2)
        g_active_vertex_edit.endpoints[1] = moved_vertices[paired_vertices[1]];
    refresh_selection_wireframe();
    return nullptr;
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeResize(JNIEnv*, jobject, jint width, jint height) {
    g_viewport_width=std::max(1,static_cast<int>(width)); g_viewport_height=std::max(1,static_cast<int>(height));
    if (g_viewport) g_viewport->resize(width,height);
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeDraw(JNIEnv*, jobject) {
    if (g_viewport) g_viewport->draw(g_camera);
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRotate(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    const auto offset = goldsrc::renderer::Vec3{
        g_camera.target.x - g_camera.position.x,
        g_camera.target.y - g_camera.position.y,
        g_camera.target.z - g_camera.position.z
    };
    const float look_distance = std::max(8.0f,
        std::sqrt(offset.x*offset.x + offset.y*offset.y + offset.z*offset.z));
    if (!g_view_initialized) {
        g_view_yaw = std::atan2(offset.y, offset.x);
        g_view_pitch = std::asin(std::max(-1.0f, std::min(1.0f, offset.z / look_distance)));
        g_view_initialized = true;
    }

    // First-person style look: the camera stays in place and only its forward
    // direction changes. Positive horizontal drag looks right; vertical drag
    // looks up/down without orbiting around the map origin.
    g_view_yaw += dx * 0.005f;
    g_view_pitch = std::max(-1.48f, std::min(1.48f, g_view_pitch - dy * 0.005f));
    const float horizontal = std::cos(g_view_pitch);
    const goldsrc::renderer::Vec3 forward{
        horizontal * std::cos(g_view_yaw),
        horizontal * std::sin(g_view_yaw),
        std::sin(g_view_pitch)
    };
    g_camera.target = {
        g_camera.position.x + forward.x * look_distance,
        g_camera.position.y + forward.y * look_distance,
        g_camera.position.z + forward.z * look_distance
    };
    g_camera.up = {0,0,1};
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRelease(JNIEnv*, jobject) {
    g_viewport.reset();
}


namespace {
bool rebuild_edited_map(std::string& error) {
    if (!g_map_editable) { error = "Open a MAP file before editing; BSP imports are read-only."; return false; }
    goldsrc::renderer::Mesh mesh;
    goldsrc::renderer::Error render_error;
    if (!goldsrc::renderer::build_map_mesh(g_document, g_materials, mesh, &render_error)) {
        error = render_error.message; return false;
    }
    if (!g_viewport || !g_viewport->upload(mesh, error)) return false;
    g_mesh = std::move(mesh);
    g_selected_wireframe.clear();
    g_selected_entity = std::numeric_limits<std::size_t>::max();
    g_selected_brush = std::numeric_limits<std::size_t>::max();
    g_selected_face = std::numeric_limits<std::size_t>::max();
    build_wireframe(g_mesh);
    if (!g_mesh.vertices.empty()) {
        goldsrc::map::Vec3 lo=g_mesh.vertices.front().position, hi=lo;
        for (const auto& v:g_mesh.vertices) {
            lo.x=std::min(lo.x,v.position.x); lo.y=std::min(lo.y,v.position.y); lo.z=std::min(lo.z,v.position.z);
            hi.x=std::max(hi.x,v.position.x); hi.y=std::max(hi.y,v.position.y); hi.z=std::max(hi.z,v.position.z);
        }
        g_camera.target={(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f,(lo.z+hi.z)*.5f};
    }
    return true;
}
bool rollback_failed_edit(const goldsrc::map::Document& before, std::size_t undo_size,
                         std::string& error) {
    const std::size_t selected_entity = g_selected_entity;
    const std::size_t selected_brush = g_selected_brush;
    const std::size_t selected_face = g_selected_face;
    g_document = before;
    g_undo_stack.resize(undo_size);
    std::string rollback_error;
    if (!rebuild_edited_map(rollback_error)) {
        error += "; rollback rebuild failed: " + rollback_error;
        return false;
    }
    if (selected_entity < g_document.entities.size()) {
        g_selected_entity = selected_entity;
        if (selected_brush < g_document.entities[selected_entity].brushes.size()) {
            g_selected_brush = selected_brush;
            build_wireframe_for(g_mesh, g_selected_wireframe, true, selected_entity, selected_brush);
            if (selected_face < g_document.entities[selected_entity].brushes[selected_brush].faces.size())
                g_selected_face = selected_face;
        } else {
            g_selected_brush = std::numeric_limits<std::size_t>::max();
            append_entity_marker(g_document.entities[selected_entity], g_selected_wireframe);
        }
    }
    return true;
}
std::size_t ensure_worldspawn() {
    for (std::size_t i=0;i<g_document.entities.size();++i) {
        const auto* c=g_document.entities[i].find_property("classname");
        if (c && *c=="worldspawn") return i;
    }
    goldsrc::map::Entity world;
    world.set_property("classname","worldspawn");
    g_document.entities.insert(g_document.entities.begin(),std::move(world));
    return 0;
}
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeCreateBrush(JNIEnv* env,jobject,jfloat cx,jfloat cy,jfloat cz,jfloat size) {
    if (!g_map_editable) return env->NewStringUTF("Open a MAP file first. BSP imports are read-only.");
    if (!std::isfinite(cx)||!std::isfinite(cy)||!std::isfinite(cz)||!std::isfinite(size)||size<8||size>8192)
        return env->NewStringUTF("Invalid brush position or size.");
    const float a=size*.5f,x0=cx-a,x1=cx+a,y0=cy-a,y1=cy+a,z0=cz-a,z1=cz+a;
    const goldsrc::map::Vec3 p[6][3]={
      {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}},
      {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1}},
      {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1}},
      {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1}},
      {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1}},
      {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}
    };
    goldsrc::map::Brush brush;
    const char* names[]={"STONE","STONE","STONE","STONE","STONE","STONE"};
    for(int i=0;i<6;++i) {
      goldsrc::map::Face face; face.points[0]=p[i][0];face.points[1]=p[i][1];face.points[2]=p[i][2];
      face.texture=names[i]; face.mapping=goldsrc::map::TextureMapping::Legacy;
      face.scale_u=1;face.scale_v=1; brush.faces.push_back(std::move(face));
    }
    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    push_undo_state();
    g_document.entities[ensure_worldspawn()].brushes.push_back(std::move(brush));
    std::string error;
    if(!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeCreateBrushFromDrag(JNIEnv* env, jobject, jint view,
                                                               jfloat h0, jfloat v0,
                                                               jfloat h1, jfloat v1) {
    if (!g_map_editable)
        return env->NewStringUTF("请先新建或打开 MAP 文件；BSP 导入内容为只读。");
    if (view < 0 || view > 2 || !std::isfinite(h0) || !std::isfinite(v0) ||
        !std::isfinite(h1) || !std::isfinite(v1))
        return env->NewStringUTF("实体块拖动范围无效。");

    const float a = std::min(h0, h1), b = std::max(h0, h1);
    const float c = std::min(v0, v1), d = std::max(v0, v1);
    if (b - a < 8.0f || d - c < 8.0f || b - a > 8192.0f || d - c > 8192.0f)
        return env->NewStringUTF("实体块宽度和高度必须在 8 到 8192 单位之间。");

    constexpr float half_depth = 64.0f;
    float x0, x1, y0, y1, z0, z1;
    if (view == 0) {          // Top: X/Y footprint, fixed Z thickness.
        x0 = a; x1 = b; y0 = c; y1 = d; z0 = -half_depth; z1 = half_depth;
    } else if (view == 1) {   // Front: X/Z footprint, fixed Y thickness.
        x0 = a; x1 = b; y0 = -half_depth; y1 = half_depth; z0 = c; z1 = d;
    } else {                  // Side: Y/Z footprint, fixed X thickness.
        x0 = -half_depth; x1 = half_depth; y0 = a; y1 = b; z0 = c; z1 = d;
    }

    const goldsrc::map::Vec3 p[6][3] = {
        {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}},
        {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1}},
        {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1}},
        {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1}},
        {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1}},
        {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}
    };
    goldsrc::map::Brush brush;
    for (int i = 0; i < 6; ++i) {
        goldsrc::map::Face face;
        face.points[0] = p[i][0];
        face.points[1] = p[i][1];
        face.points[2] = p[i][2];
        face.texture = "STONE";
        face.mapping = goldsrc::map::TextureMapping::Legacy;
        face.scale_u = 1;
        face.scale_v = 1;
        brush.faces.push_back(std::move(face));
    }

    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    push_undo_state();
    g_document.entities[ensure_worldspawn()].brushes.push_back(std::move(brush));
    std::string error;
    if (!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeMoveSelectedBrush(JNIEnv* env, jobject, jint view,
                                                             jfloat delta_h, jfloat delta_v,
                                                             jboolean begin_move) {
    if (!g_map_editable)
        return env->NewStringUTF("BSP 导入内容为只读，不能移动实体块。");
    if (view < 0 || view > 2 || !std::isfinite(delta_h) || !std::isfinite(delta_v))
        return env->NewStringUTF("移动距离无效。");
    if (g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size())
        return env->NewStringUTF("Nothing is selected.");

    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    if (view == 0) { dx = delta_h; dy = delta_v; }
    else if (view == 1) { dx = delta_h; dz = delta_v; }
    else { dy = delta_h; dz = delta_v; }

    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    if (g_selected_brushes.empty()) g_selected_brushes.emplace_back(g_selected_entity,g_selected_brush);
    if (begin_move == JNI_TRUE) push_undo_state();
    for (const auto& item : g_selected_brushes) {
        if (item.first>=g_document.entities.size() || item.second>=g_document.entities[item.first].brushes.size()) continue;
        auto& brush=g_document.entities[item.first].brushes[item.second];
        for (auto& face:brush.faces) for (auto& point:face.points) { point.x+=dx; point.y+=dy; point.z+=dz; }
    }

    const std::size_t entity_index = g_selected_entity;
    const std::size_t brush_index = g_selected_brush;
    const auto camera_before_move = g_camera;
    std::string error;
    if (!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    g_camera = camera_before_move;

    if (entity_index < g_document.entities.size() &&
        brush_index < g_document.entities[entity_index].brushes.size()) {
        g_selected_entity = entity_index;
        g_selected_brush = brush_index;
        refresh_selection_wireframe();
    }
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeScaleSelectedBrush(JNIEnv* env, jobject,
                                                              jfloat sx, jfloat sy, jfloat sz) {
    if (!g_map_editable) return env->NewStringUTF("BSP 导入内容为只读，不能缩放实体块。");
    if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(sz) ||
        sx < 0.05f || sy < 0.05f || sz < 0.05f || sx > 20.0f || sy > 20.0f || sz > 20.0f)
        return env->NewStringUTF("缩放比例必须在 0.05 到 20 之间。");
    if (g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size())
        return env->NewStringUTF("请先选择一个实体块。");

    auto& brush = g_document.entities[g_selected_entity].brushes[g_selected_brush];
    if (brush.faces.empty()) return env->NewStringUTF("选中的实体块没有有效面。");
    goldsrc::map::Vec3 center{};
    std::size_t point_count = 0;
    for (const auto& face : brush.faces) for (const auto& point : face.points) {
        center.x += point.x; center.y += point.y; center.z += point.z; ++point_count;
    }
    if (!point_count) return env->NewStringUTF("选中的实体块没有有效顶点。");
    center.x /= static_cast<float>(point_count);
    center.y /= static_cast<float>(point_count);
    center.z /= static_cast<float>(point_count);

    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    push_undo_state();
    for (auto& face : brush.faces) for (auto& point : face.points) {
        point.x = center.x + (point.x - center.x) * sx;
        point.y = center.y + (point.y - center.y) * sy;
        point.z = center.z + (point.z - center.z) * sz;
    }
    const auto entity_index = g_selected_entity;
    const auto brush_index = g_selected_brush;
    std::string error;
    if (!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    g_selected_entity = entity_index;
    g_selected_brush = brush_index;
    build_wireframe_for(g_mesh, g_selected_wireframe, true, entity_index, brush_index);
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRotateSelectedBrush(JNIEnv* env, jobject, jfloat degrees) {
    if (!g_map_editable) return env->NewStringUTF("BSP 导入内容为只读，不能旋转实体块。");
    if (!std::isfinite(degrees) || std::fabs(degrees) > 3600.0f)
        return env->NewStringUTF("旋转角度无效。");
    if (g_selected_entity >= g_document.entities.size() ||
        g_selected_brush >= g_document.entities[g_selected_entity].brushes.size())
        return env->NewStringUTF("请先选择一个实体块。");

    auto& brush = g_document.entities[g_selected_entity].brushes[g_selected_brush];
    if (brush.faces.empty()) return env->NewStringUTF("选中的实体块没有有效面。");
    goldsrc::map::Vec3 center{};
    std::size_t point_count = 0;
    for (const auto& face : brush.faces) for (const auto& point : face.points) {
        center.x += point.x; center.y += point.y; center.z += point.z; ++point_count;
    }
    if (!point_count) return env->NewStringUTF("选中的实体块没有有效顶点。");
    center.x /= static_cast<float>(point_count);
    center.y /= static_cast<float>(point_count);
    center.z /= static_cast<float>(point_count);

    const float radians = degrees * 0.01745329251994329577f;
    const float cs = std::cos(radians), sn = std::sin(radians);
    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    push_undo_state();
    for (auto& face : brush.faces) for (auto& point : face.points) {
        const float x = point.x - center.x;
        const float y = point.y - center.y;
        point.x = center.x + x * cs - y * sn;
        point.y = center.y + x * sn + y * cs;
    }
    const auto entity_index = g_selected_entity;
    const auto brush_index = g_selected_brush;
    std::string error;
    if (!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    g_selected_entity = entity_index;
    g_selected_brush = brush_index;
    build_wireframe_for(g_mesh, g_selected_wireframe, true, entity_index, brush_index);
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeCreateEntity(JNIEnv* env,jobject,jstring classname,jfloat x,jfloat y,jfloat z) {
    if(!g_map_editable) return env->NewStringUTF("Open a MAP file first. BSP imports are read-only.");
    if(!classname) return env->NewStringUTF("Entity classname is empty.");
    const char* raw=env->GetStringUTFChars(classname,nullptr);
    if(!raw) return env->NewStringUTF("Could not read entity classname.");
    std::string name(raw); env->ReleaseStringUTFChars(classname,raw);
    if(name.empty()||name.size()>128||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))
      return env->NewStringUTF("Invalid entity classname or origin.");
    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    push_undo_state();
    goldsrc::map::Entity entity; entity.set_property("classname",name);
    entity.set_property("origin",std::to_string(x)+" "+std::to_string(y)+" "+std::to_string(z));
    g_document.entities.push_back(std::move(entity));
    const std::size_t new_entity_index = g_document.entities.size() - 1;
    std::string error;
    if(!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    g_selected_entity = new_entity_index;
    g_selected_brush = std::numeric_limits<std::size_t>::max();
    g_selected_brushes.clear();
    g_selected_wireframe.clear();
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeSetSelectedEntityProperty(JNIEnv* env,jobject,jstring key,jstring value) {
    if(!g_map_editable) return env->NewStringUTF("Open a MAP file first. BSP imports are read-only.");
    if(g_selected_entity>=g_document.entities.size()) return env->NewStringUTF("Select an entity or one of its brushes first.");
    if(!key||!value) return env->NewStringUTF("Property key and value are required.");
    const char* k=env->GetStringUTFChars(key,nullptr); const char* v=env->GetStringUTFChars(value,nullptr);
    if(!k||!v) { if(k)env->ReleaseStringUTFChars(key,k);if(v)env->ReleaseStringUTFChars(value,v);return env->NewStringUTF("Could not read property."); }
    std::string ks(k),vs(v);env->ReleaseStringUTFChars(key,k);env->ReleaseStringUTFChars(value,v);
    if(ks.empty()||ks.size()>128||vs.size()>1024) return env->NewStringUTF("Property is empty or too long.");
    const auto document_before = g_document;
    const std::size_t undo_size_before = g_undo_stack.size();
    push_undo_state();
    g_document.entities[g_selected_entity].set_property(ks,vs);
    std::string error;
    if(!rebuild_edited_map(error)) {
        rollback_failed_edit(document_before, undo_size_before, error);
        return env->NewStringUTF(error.c_str());
    }
    return nullptr;
}


extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeValidateMap(JNIEnv* env, jobject) {
    if (!g_map_editable) {
        return env->NewStringUTF("ERROR:Open a MAP document first; BSP imports are read-only.");
    }
    const auto issues = goldsrc::map::validate(g_document);
    if (issues.empty()) return env->NewStringUTF("No structural issues found.");

    std::ostringstream report;
    report << "Found " << issues.size() << " issue(s):\n";
    for (const auto& issue : issues) {
        report << (issue.severity == goldsrc::map::ValidationSeverity::Error ? "[ERROR] " : "[WARNING] ");
        bool has_location = false;
        if (issue.entity_index != static_cast<std::size_t>(-1)) {
            report << "Entity " << (issue.entity_index + 1);
            has_location = true;
        }
        if (issue.brush_index != static_cast<std::size_t>(-1)) {
            report << (has_location ? ", " : "") << "Brush " << (issue.brush_index + 1);
            has_location = true;
        }
        if (issue.face_index != static_cast<std::size_t>(-1)) {
            report << (has_location ? ", " : "") << "Face " << (issue.face_index + 1);
            has_location = true;
        }
        if (has_location) report << ": ";
        report << issue.message << '\n';
    }
    return env->NewStringUTF(report.str().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeSerializeMap(JNIEnv* env,jobject) {
    if(!g_map_editable) return env->NewStringUTF("This document is not an editable MAP.");
    std::string output,error;
    if(!g_document.serialize(output,&error)) return env->NewStringUTF(("ERROR:"+error).c_str());
    return env->NewStringUTF(output.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeZoom(JNIEnv*,jobject,jfloat factor) {
    if(!std::isfinite(factor)||factor<=0.0f) return;
    const float dx=g_camera.target.x-g_camera.position.x;
    const float dy=g_camera.target.y-g_camera.position.y;
    const float dz=g_camera.target.z-g_camera.position.z;
    const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(!std::isfinite(distance)||distance<1e-4f) return;

    // Free-fly translation: move the eye and its look target together.
    // Unlike zoom, this does not alter or clamp the eye-to-target distance.
    // A logarithmic scale delta makes pinch movement proportional and smooth.
    const float travel=std::max(-4096.0f,std::min(4096.0f,std::log(factor)*512.0f));
    const float mx=(dx/distance)*travel;
    const float my=(dy/distance)*travel;
    const float mz=(dz/distance)*travel;
    g_camera.position.x += mx;
    g_camera.position.y += my;
    g_camera.position.z += mz;
    g_camera.target.x += mx;
    g_camera.target.y += my;
    g_camera.target.z += mz;
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeSetShowTransparentEntities(JNIEnv*,jobject,jboolean show) {
    g_show_transparent_entities = show == JNI_TRUE;
    if (g_viewport) g_viewport->set_show_transparent_entities(g_show_transparent_entities);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeGetEntityList(JNIEnv* env,jobject) {
    if(!g_map_editable) return env->NewStringUTF("");
    std::string text;
    for(std::size_t i=0;i<g_document.entities.size();++i) {
        const auto& entity=g_document.entities[i];
        const auto* classname=entity.find_property("classname");
        const auto* origin=entity.find_property("origin");
        text += std::to_string(i) + " | " + (classname?*classname:"<unnamed>") +
                " | " + (origin?*origin:"brush entity") + "\n";
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeSelectEntity(JNIEnv* env,jobject,jint index) {
    if(!g_map_editable) return env->NewStringUTF("BSP imports are read-only.");
    if(index<0 || static_cast<std::size_t>(index)>=g_document.entities.size())
        return env->NewStringUTF("Entity index is out of range.");
    g_selected_brushes.clear();
    g_selected_entity=static_cast<std::size_t>(index);
    g_selected_brush=std::numeric_limits<std::size_t>::max();
    g_selected_wireframe.clear();
    if(!g_document.entities[g_selected_entity].brushes.empty()) {
        g_selected_brush=0;
        g_selected_brushes.emplace_back(g_selected_entity,g_selected_brush);
        refresh_selection_wireframe();
    } else {
        append_entity_marker(g_document.entities[g_selected_entity],g_selected_wireframe);
    }
    return nullptr;
}


extern "C" JNIEXPORT jint JNICALL
Java_com_goldsrcstudio_MainActivity_nativeCopySelection(JNIEnv*, jobject) {
    if (!g_map_editable || g_selected_brushes.empty()) return 0;
    g_brush_clipboard.clear();
    for (const auto& item : g_selected_brushes) {
        if (item.first >= g_document.entities.size() ||
            item.second >= g_document.entities[item.first].brushes.size()) continue;
        g_brush_clipboard.emplace_back(item.first, g_document.entities[item.first].brushes[item.second]);
    }
    g_clipboard_offset = 16.0f;
    return static_cast<jint>(g_brush_clipboard.size());
}

extern "C" JNIEXPORT jint JNICALL
Java_com_goldsrcstudio_MainActivity_nativePasteSelection(JNIEnv*, jobject) {
    if (!g_map_editable || g_brush_clipboard.empty()) return 0;
    const auto before = g_document;
    const auto undo_size = g_undo_stack.size();
    std::vector<std::pair<std::size_t,std::size_t>> pasted;
    push_undo_state();
    for (const auto& item : g_brush_clipboard) {
        if (item.first >= g_document.entities.size()) continue;
        auto brush = item.second;
        for (auto& face : brush.faces) for (auto& point : face.points) {
            point.x += g_clipboard_offset;
            point.y += g_clipboard_offset;
            point.z += g_clipboard_offset;
        }
        auto& target = g_document.entities[item.first].brushes;
        target.push_back(std::move(brush));
        pasted.emplace_back(item.first,target.size()-1);
    }
    if (pasted.empty()) {
        g_undo_stack.resize(undo_size);
        return 0;
    }
    std::string error;
    if (!rebuild_edited_map(error)) {
        rollback_failed_edit(before,undo_size,error);
        return 0;
    }
    g_selected_brushes = std::move(pasted);
    g_selected_entity = g_selected_brushes.back().first;
    g_selected_brush = g_selected_brushes.back().second;
    g_selected_face = std::numeric_limits<std::size_t>::max();
    refresh_selection_wireframe();
    g_clipboard_offset += 16.0f;
    return static_cast<jint>(g_selected_brushes.size());
}

extern "C" JNIEXPORT jint JNICALL
Java_com_goldsrcstudio_MainActivity_nativeDuplicateSelection(JNIEnv*, jobject) {
    if (!g_map_editable || g_selected_brushes.empty()) return 0;
    g_brush_clipboard.clear();
    for (const auto& item : g_selected_brushes) {
        if (item.first >= g_document.entities.size() ||
            item.second >= g_document.entities[item.first].brushes.size()) continue;
        g_brush_clipboard.emplace_back(item.first,g_document.entities[item.first].brushes[item.second]);
    }
    g_clipboard_offset = 16.0f;
    // Duplicate is one atomic edit and leaves the newly created copies selected.
    const auto before = g_document;
    const auto undo_size = g_undo_stack.size();
    std::vector<std::pair<std::size_t,std::size_t>> duplicated;
    push_undo_state();
    for (const auto& item : g_brush_clipboard) {
        if (item.first >= g_document.entities.size()) continue;
        auto brush = item.second;
        for (auto& face : brush.faces) for (auto& point : face.points) {
            point.x += g_clipboard_offset; point.y += g_clipboard_offset; point.z += g_clipboard_offset;
        }
        auto& target = g_document.entities[item.first].brushes;
        target.push_back(std::move(brush));
        duplicated.emplace_back(item.first,target.size()-1);
    }
    if (duplicated.empty()) { g_undo_stack.resize(undo_size); return 0; }
    std::string error;
    if (!rebuild_edited_map(error)) { rollback_failed_edit(before,undo_size,error); return 0; }
    g_selected_brushes = std::move(duplicated);
    g_selected_entity = g_selected_brushes.back().first;
    g_selected_brush = g_selected_brushes.back().second;
    g_selected_face = std::numeric_limits<std::size_t>::max();
    refresh_selection_wireframe();
    return static_cast<jint>(g_selected_brushes.size());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeDeleteSelection(JNIEnv* env,jobject) {
    if (!g_map_editable) return env->NewStringUTF("BSP imports are read-only.");
    if (!g_selected_brushes.empty()) {
        const auto before = g_document;
        const auto undo_size = g_undo_stack.size();
        auto selected = g_selected_brushes;
        std::sort(selected.begin(), selected.end(), [](const auto& a,const auto& b) {
            return a.first != b.first ? a.first > b.first : a.second > b.second;
        });
        push_undo_state();
        for (const auto& item : selected) {
            if (item.first >= g_document.entities.size()) continue;
            auto& brushes = g_document.entities[item.first].brushes;
            if (item.second < brushes.size())
                brushes.erase(brushes.begin()+static_cast<std::ptrdiff_t>(item.second));
        }
        std::string error;
        if (!rebuild_edited_map(error)) {
            rollback_failed_edit(before,undo_size,error);
            return env->NewStringUTF(error.c_str());
        }
        clear_brush_selection();
        return nullptr;
    }
    if (g_selected_entity >= g_document.entities.size())
        return env->NewStringUTF("Nothing is selected.");
    const auto* classname = g_document.entities[g_selected_entity].find_property("classname");
    if (classname && *classname == "worldspawn")
        return env->NewStringUTF("The worldspawn entity cannot be deleted.");
    const auto before = g_document;
    const auto undo_size = g_undo_stack.size();
    push_undo_state();
    g_document.entities.erase(g_document.entities.begin()+static_cast<std::ptrdiff_t>(g_selected_entity));
    std::string error;
    if (!rebuild_edited_map(error)) {
        rollback_failed_edit(before,undo_size,error);
        return env->NewStringUTF(error.c_str());
    }
    clear_brush_selection();
    return nullptr;
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeUndo(JNIEnv* env,jobject) {
    if(!g_map_editable) return env->NewStringUTF("BSP imports are read-only.");
    if(g_undo_stack.empty()) return env->NewStringUTF("Nothing to undo.");
    g_redo_stack.push_back(g_document);
    g_document=std::move(g_undo_stack.back());
    g_undo_stack.pop_back();
    std::string error;
    if(!rebuild_edited_map(error)) return env->NewStringUTF(error.c_str());
    clear_brush_selection();
    return nullptr;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRedo(JNIEnv* env,jobject) {
    if(!g_map_editable) return env->NewStringUTF("BSP imports are read-only.");
    if(g_redo_stack.empty()) return env->NewStringUTF("Nothing to redo.");
    g_undo_stack.push_back(g_document);
    g_document=std::move(g_redo_stack.back());
    g_redo_stack.pop_back();
    std::string error;
    if(!rebuild_edited_map(error)) return env->NewStringUTF(error.c_str());
    clear_brush_selection();
    return nullptr;
}
