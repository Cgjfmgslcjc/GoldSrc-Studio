#include "goldsrc/geometry.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <fstream>
#include <sstream>
#include <utility>

using namespace goldsrc;

static map::Face face(map::Vec3 a, map::Vec3 b, map::Vec3 c, const char* texture) {
    map::Face result;
    result.points[0] = a;
    result.points[1] = b;
    result.points[2] = c;
    result.texture = texture;
    return result;
}

int main() {
    map::Brush cube;
    cube.faces.push_back(face({1,-1,-1}, {1,1,-1}, {1,1,1}, "X_POS"));
    cube.faces.push_back(face({-1,-1,-1}, {-1,-1,1}, {-1,1,1}, "X_NEG"));
    cube.faces.push_back(face({-1,1,-1}, {-1,1,1}, {1,1,1}, "Y_POS"));
    cube.faces.push_back(face({-1,-1,-1}, {1,-1,-1}, {1,-1,1}, "Y_NEG"));
    cube.faces.push_back(face({-1,-1,1}, {1,-1,1}, {1,1,1}, "Z_POS"));
    cube.faces.push_back(face({-1,-1,-1}, {-1,1,-1}, {1,1,-1}, "Z_NEG"));

    geometry::BrushMesh mesh;
    geometry::Error error;
    assert(geometry::build_convex_brush(cube, mesh, &error));
    assert(mesh.vertices.size() == 8);
    assert(mesh.faces.size() == 6);
    for (const auto& polygon : mesh.faces) {
        assert(polygon.indices.size() == 4);
        const auto a = mesh.vertices[polygon.indices[0]];
        const auto b = mesh.vertices[polygon.indices[1]];
        const auto c = mesh.vertices[polygon.indices[2]];
        const float abx = b.x - a.x, aby = b.y - a.y, abz = b.z - a.z;
        const float acx = c.x - a.x, acy = c.y - a.y, acz = c.z - a.z;
        const float nx = aby * acz - abz * acy;
        const float ny = abz * acx - abx * acz;
        const float nz = abx * acy - aby * acx;
        const float cx = (a.x + b.x + c.x) / 3.0f;
        const float cy = (a.y + b.y + c.y) / 3.0f;
        const float cz = (a.z + b.z + c.z) / 3.0f;
        assert(nx * cx + ny * cy + nz * cz > 0);
    }

    // Reversing every plane winding should still produce the same solid.
    map::Brush reversed = cube;
    for (auto& f : reversed.faces) std::swap(f.points[1], f.points[2]);
    geometry::BrushMesh reversed_mesh;
    assert(geometry::build_convex_brush(reversed, reversed_mesh, &error));
    assert(reversed_mesh.vertices.size() == 8);

    // Exporters can reverse individual face windings independently.
    map::Brush mixed_winding = cube;
    for (std::size_t i = 0; i < mixed_winding.faces.size(); i += 2)
        std::swap(mixed_winding.faces[i].points[1], mixed_winding.faces[i].points[2]);
    geometry::BrushMesh mixed_mesh;
    assert(geometry::build_convex_brush(mixed_winding, mixed_mesh, &error));
    assert(mixed_mesh.vertices.size() == 8);

    // QuArK/GenSurf terrain MAPs may use plane-defining points that are far
    // outside the actual face polygon. Their winding cannot be inferred from
    // the average of those points; select a consistent convex half-space set.
    map::Brush terrain_brush;
    terrain_brush.faces.push_back(face(
        {-1024,0,0}, {-1024,0,128}, {-1024,128,0}, "SIDE_A"));
    terrain_brush.faces.push_back(face(
        {0,-128,0}, {128,-32,0}, {0,-128,128}, "SIDE_B"));
    terrain_brush.faces.push_back(face(
        {-85.33334f,0,0}, {-85.33334f,0,128}, {-170.66667f,128,0}, "SIDE_C"));
    terrain_brush.faces.push_back(face(
        {0,0,-128}, {128,0,-128}, {0,128,-128}, "BOTTOM"));
    terrain_brush.faces.push_back(face(
        {0,0,7.55556f}, {0,128,7.11111f}, {128,0,17.38889f}, "SLOPE"));
    geometry::BrushMesh terrain_mesh;
    assert(geometry::build_convex_brush(terrain_brush, terrain_mesh, &error));
    assert(terrain_mesh.faces.size() == 5);
    assert(terrain_mesh.vertices.size() == 6);

    map::Brush invalid;
    invalid.faces.push_back(face({0,0,0}, {1,0,0}, {2,0,0}, "DEGENERATE"));
    assert(!geometry::build_convex_brush(invalid, mesh, &error));

    // Full QuArK 6.2 GenSurf map regression: every terrain brush must
    // parse and reconstruct as a closed convex solid, not merely one sample.
    std::ifstream terrain_file(std::string(GOLDSRC_TEST_FIXTURE_DIR) + "/surf1.map");
    assert(terrain_file.good());
    std::ostringstream terrain_stream;
    terrain_stream << terrain_file.rdbuf();
    map::Document terrain_document;
    std::string terrain_parse_error;
    assert(map::Document::parse(terrain_stream.str(), terrain_document, &terrain_parse_error));
    std::size_t terrain_brush_count = 0;
    for (const map::Entity& entity : terrain_document.entities) {
        for (const map::Brush& terrain : entity.brushes) {
            geometry::BrushMesh terrain_result;
            assert(geometry::build_convex_brush(terrain, terrain_result, &error));
            assert(terrain_result.faces.size() == terrain.faces.size());
            for (const auto& polygon : terrain_result.faces)
                assert(polygon.indices.size() >= 3);
            ++terrain_brush_count;
        }
    }
    assert(terrain_brush_count == 52);

    std::cout << "Geometry tests passed\n";
    return 0;
}
