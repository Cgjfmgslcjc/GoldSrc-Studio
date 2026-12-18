#include "gles_viewport.hpp"

#include "goldsrc/map.hpp"
#include "goldsrc/material.hpp"
#include "goldsrc/renderer.hpp"

#include <jni.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
std::unique_ptr<goldsrc::android_viewport::GlesViewport> g_viewport;
goldsrc::renderer::Camera g_camera;
goldsrc::material::Library g_materials;
float g_orbit_yaw = 0.0f;
float g_orbit_pitch = 0.0f;
bool g_orbit_initialized = false;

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
    const auto demo = make_demo_mesh();
    if (!g_viewport->upload(demo,error)) {
        g_viewport.reset();
        return env->NewStringUTF(error.c_str());
    }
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
    g_orbit_initialized = false;
    g_camera.position = {center.x + radius * 1.8f,
                         center.y - radius * 1.8f,
                         center.z + radius * 1.35f};
    g_camera.up = {0.0f, 0.0f, 1.0f};
    g_camera.near_clip = std::max(0.1f, radius / 1000.0f);
    g_camera.far_clip = std::max(8192.0f, radius * 12.0f);
    return nullptr;
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeResize(JNIEnv*, jobject, jint width, jint height) {
    if (g_viewport) g_viewport->resize(width,height);
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeDraw(JNIEnv*, jobject) {
    if (g_viewport) g_viewport->draw(g_camera);
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRotate(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    const auto offset = goldsrc::renderer::Vec3{
        g_camera.position.x - g_camera.target.x,
        g_camera.position.y - g_camera.target.y,
        g_camera.position.z - g_camera.target.z
    };
    const float radius = std::max(20.0f, std::sqrt(offset.x*offset.x + offset.y*offset.y + offset.z*offset.z));
    if (!g_orbit_initialized) {
        g_orbit_yaw = std::atan2(offset.y, offset.x);
        g_orbit_pitch = std::asin(std::max(-1.0f, std::min(1.0f, offset.z / radius)));
        g_orbit_initialized = true;
    }
    g_orbit_yaw += dx * 0.006f;
    g_orbit_pitch = std::max(-1.35f,std::min(1.35f,g_orbit_pitch + dy * 0.006f));
    const float horizontal = radius * std::cos(g_orbit_pitch);
    g_camera.position = {g_camera.target.x + horizontal*std::cos(g_orbit_yaw),
                         g_camera.target.y + horizontal*std::sin(g_orbit_yaw),
                         g_camera.target.z + radius*std::sin(g_orbit_pitch)};
    g_camera.up = {0,0,1};
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRelease(JNIEnv*, jobject) {
    g_viewport.reset();
}
