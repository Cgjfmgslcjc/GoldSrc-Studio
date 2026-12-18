#pragma once

#include "goldsrc/renderer.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <string>

namespace goldsrc::renderer {

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;
};

struct Mat4 {
    // OpenGL-compatible column-major matrix.
    std::array<float, 16> values{};
};

struct Camera {
    Vec3 position{0, 0, 128};
    Vec3 target{0, 0, 0};
    Vec3 up{0, 0, 1};
    float vertical_fov_degrees = 60.0f;
    float near_clip = 0.1f;
    float far_clip = 8192.0f;
};

struct Ray {
    Vec3 origin;
    Vec3 direction;
};

struct PickHit {
    bool hit = false;
    std::size_t face_index = std::numeric_limits<std::size_t>::max();
    std::uint32_t triangle_first_index = 0;
    float distance = 0;
    Vec3 position;
};

struct ViewportError {
    std::string message;
};

// Builds projection * view using OpenGL clip-space conventions (-1..1 Z).
bool build_view_projection(const Camera& camera, std::uint32_t width,
                           std::uint32_t height, Mat4& out,
                           ViewportError* error = nullptr);

// Converts top-left-origin pixel coordinates into a normalized world-space ray.
bool make_screen_ray(const Camera& camera, std::uint32_t width,
                     std::uint32_t height, float pixel_x, float pixel_y,
                     Ray& out, ViewportError* error = nullptr);

// Intersects the ray with the indexed triangles and returns the nearest face.
bool pick_mesh(const Mesh& mesh, const Ray& ray, PickHit& out,
               ViewportError* error = nullptr);

} // namespace goldsrc::renderer
