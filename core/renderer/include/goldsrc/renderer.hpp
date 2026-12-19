#pragma once

#include "goldsrc/geometry.hpp"
#include "goldsrc/material.hpp"
#include "goldsrc/map.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace goldsrc::renderer {

struct Vec2 {
    float u = 0;
    float v = 0;
};

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

struct RenderVertex {
    map::Vec3 position;
    map::Vec3 normal;
    Vec2 uv;
};

struct RenderTexture {
    std::string name;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<Color> pixels;
    bool has_transparency = false;
};

struct RenderFace {
    std::string texture_name;
    std::size_t entity_index = 0;
    std::size_t brush_index = 0;
    std::size_t face_index = 0;
    std::size_t texture_index = std::numeric_limits<std::size_t>::max();
    bool texture_found = false;
    float opacity = 1.0f;
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
};

struct Mesh {
    std::vector<RenderVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<RenderTexture> textures;
    std::vector<RenderFace> faces;
};

struct Error {
    std::string message;
};

// Builds a CPU-side indexed triangle mesh from MAP convex brushes.
// Valve 220 UVs use their explicit axes. Legacy UVs use a stable planar
// projection derived from the face normal; exact Hammer legacy axis selection
// compatibility is intentionally a separate follow-up.
bool build_map_mesh(const map::Document& document,
                    const material::Library& materials,
                    Mesh& out, Error* error = nullptr,
                    float geometry_epsilon = 0.01f);

} // namespace goldsrc::renderer
