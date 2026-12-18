#include "gles_viewport.hpp"

#include <jni.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace {
std::unique_ptr<goldsrc::android_viewport::GlesViewport> g_viewport;
goldsrc::renderer::Camera g_camera;

goldsrc::renderer::Mesh make_demo_mesh() {
    using namespace goldsrc::renderer;
    Mesh mesh;
    const Vec3 positions[] = {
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
    const float radius = 190.0f;
    static float yaw = 0.65f;
    static float pitch = 0.45f;
    yaw += dx * 0.006f;
    pitch = std::max(-1.35f,std::min(1.35f,pitch + dy * 0.006f));
    const float horizontal = radius * std::cos(pitch);
    g_camera.position = {horizontal*std::cos(yaw),horizontal*std::sin(yaw),
                         radius*std::sin(pitch)};
    g_camera.target = {0,0,0};
    g_camera.up = {0,0,1};
}

extern "C" JNIEXPORT void JNICALL
Java_com_goldsrcstudio_MainActivity_nativeRelease(JNIEnv*, jobject) {
    g_viewport.reset();
}
