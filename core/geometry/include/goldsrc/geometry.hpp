#pragma once

#include "goldsrc/map.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace goldsrc::geometry {

struct Polygon {
    std::string texture;
    std::vector<std::uint32_t> indices;
};

struct BrushMesh {
    std::vector<map::Vec3> vertices;
    std::vector<Polygon> faces;
};

struct Error {
    std::string message;
};

// Reconstruct a convex brush from its MAP face planes. The function accepts
// either consistent outward-facing or consistent inward-facing plane winding.
bool build_convex_brush(const map::Brush& brush, BrushMesh& out,
                        Error* error = nullptr, float epsilon = 0.01f);

} // namespace goldsrc::geometry
