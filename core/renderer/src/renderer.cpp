#include "goldsrc/renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <utility>

namespace goldsrc::renderer {
namespace {

struct DVec3 { double x, y, z; };

DVec3 sub(map::Vec3 a, map::Vec3 b) {
    return {static_cast<double>(a.x) - b.x,
            static_cast<double>(a.y) - b.y,
            static_cast<double>(a.z) - b.z};
}
DVec3 cross(DVec3 a, DVec3 b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
double dot(DVec3 a, DVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
double length(DVec3 a) { return std::sqrt(dot(a,a)); }

void set_error(Error* error, const std::string& message) {
    if (error) error->message = message;
}

bool finite_vec(map::Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

map::Vec3 normal_of(const std::vector<map::Vec3>& points) {
    const DVec3 n = cross(sub(points[1], points[0]), sub(points[2], points[0]));
    const double magnitude = length(n);
    if (magnitude < 1e-12 || !std::isfinite(magnitude)) return {};
    return {static_cast<float>(n.x/magnitude),
            static_cast<float>(n.y/magnitude),
            static_cast<float>(n.z/magnitude)};
}

// MAP face projections are expressed in texture-pixel units; normalization happens after material resolution.
Vec2 project_uv(const map::Face& face, map::Vec3 p, map::Vec3 normal) {
    double u = 0, v = 0;
    if (face.mapping == map::TextureMapping::Valve220) {
        u = static_cast<double>(p.x)*face.u_axis[0] +
            static_cast<double>(p.y)*face.u_axis[1] +
            static_cast<double>(p.z)*face.u_axis[2] + face.u_axis[3];
        v = static_cast<double>(p.x)*face.v_axis[0] +
            static_cast<double>(p.y)*face.v_axis[1] +
            static_cast<double>(p.z)*face.v_axis[2] + face.v_axis[3];
        if (std::abs(face.scale_u) > 1e-12) u /= face.scale_u;
        if (std::abs(face.scale_v) > 1e-12) v /= face.scale_v;
    } else {
        const DVec3 n{normal.x, normal.y, normal.z};
        const DVec3 reference = std::abs(n.z) < 0.9 ? DVec3{0,0,1} : DVec3{0,1,0};
        DVec3 axis_u = cross(reference, n);
        const double magnitude = length(axis_u);
        if (magnitude > 1e-12) {
            axis_u = {axis_u.x/magnitude, axis_u.y/magnitude, axis_u.z/magnitude};
        }
        const DVec3 axis_v = cross(n, axis_u);
        const double radians = static_cast<double>(face.rotation) * 0.017453292519943295;
        const double c = std::cos(radians), s = std::sin(radians);
        const double raw_u = dot(axis_u, {p.x,p.y,p.z});
        const double raw_v = dot(axis_v, {p.x,p.y,p.z});
        u = (raw_u*c - raw_v*s + face.shift_u) / face.scale_u;
        v = (raw_u*s + raw_v*c + face.shift_v) / face.scale_v;
    }
    return {static_cast<float>(u), static_cast<float>(v)};
}

bool decode_render_texture(const wad::Texture& source, RenderTexture& target,
                           std::string& error) {
    if (source.width == 0 || source.height == 0 ||
        source.indexed_pixels.size() != static_cast<std::size_t>(source.width)*source.height ||
        source.palette_rgb.empty() || source.palette_rgb.size()%3 != 0) {
        error = "decoded WAD texture has inconsistent pixel or palette data";
        return false;
    }
    const std::size_t palette_count = source.palette_rgb.size()/3;
    target.name = source.name;
    target.width = source.width;
    target.height = source.height;
    target.pixels.reserve(source.indexed_pixels.size());
    const bool masked = !source.name.empty() && source.name.front() == '{';
    for (std::uint8_t index : source.indexed_pixels) {
        if (index >= palette_count) {
            error = "texture pixel references an unavailable palette color";
            return false;
        }
        const std::size_t at = static_cast<std::size_t>(index)*3;
        const std::uint8_t alpha = masked && index == 255 ? 0 : 255;
        target.pixels.push_back({source.palette_rgb[at], source.palette_rgb[at+1],
                                 source.palette_rgb[at+2], alpha});
        if (alpha == 0) target.has_transparency = true;
    }
    return true;
}

} // namespace

bool build_map_mesh(const map::Document& document,
                    const material::Library& materials,
                    Mesh& out, Error* error, float geometry_epsilon) {
    Mesh built;
    // A WAD entry is decoded once even when many MAP faces reference it.
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> texture_cache;
    for (std::size_t entity_index = 0; entity_index < document.entities.size(); ++entity_index) {
        const map::Entity& entity = document.entities[entity_index];
        for (std::size_t brush_index = 0; brush_index < entity.brushes.size(); ++brush_index) {
            const map::Brush& brush = entity.brushes[brush_index];
            geometry::BrushMesh brush_mesh;
            geometry::Error geometry_error;
            if (!geometry::build_convex_brush(brush, brush_mesh, &geometry_error,
                                               geometry_epsilon)) {
                set_error(error, "entity " + std::to_string(entity_index) +
                    ", brush " + std::to_string(brush_index) + ": " + geometry_error.message);
                return false;
            }
            for (std::size_t face_index = 0; face_index < brush_mesh.faces.size(); ++face_index) {
                const geometry::Polygon& polygon = brush_mesh.faces[face_index];
                if (polygon.indices.size() < 3) {
                    set_error(error, "geometry returned a polygon with fewer than three vertices");
                    return false;
                }
                std::vector<map::Vec3> polygon_points;
                polygon_points.reserve(polygon.indices.size());
                for (std::uint32_t index : polygon.indices) {
                    if (index >= brush_mesh.vertices.size() ||
                        !finite_vec(brush_mesh.vertices[index])) {
                        set_error(error, "geometry returned an invalid vertex index or coordinate");
                        return false;
                    }
                    polygon_points.push_back(brush_mesh.vertices[index]);
                }
                const map::Vec3 normal = normal_of(polygon_points);
                if (normal.x == 0 && normal.y == 0 && normal.z == 0) {
                    set_error(error, "geometry returned a degenerate polygon");
                    return false;
                }

                RenderFace face;
                face.texture_name = polygon.texture;
                face.entity_index = entity_index;
                face.brush_index = brush_index;
                face.face_index = face_index;
                const auto* render_mode = entity.find_property("rendermode");
                const auto* render_amount = entity.find_property("renderamt");
                if (render_mode && render_amount) {
                    char* mode_end = nullptr;
                    char* amount_end = nullptr;
                    const long mode = std::strtol(render_mode->c_str(), &mode_end, 10);
                    const long amount = std::strtol(render_amount->c_str(), &amount_end, 10);
                    if (mode_end != render_mode->c_str() && *mode_end == '\0' &&
                        amount_end != render_amount->c_str() && *amount_end == '\0' &&
                        mode != 0 && amount >= 0 && amount <= 255) {
                        face.opacity = static_cast<float>(amount) / 255.0f;
                    }
                }
                if (built.indices.size() > std::numeric_limits<std::uint32_t>::max()) {
                    set_error(error, "render mesh exceeds 32-bit index offsets");
                    return false;
                }
                face.first_index = static_cast<std::uint32_t>(built.indices.size());

                material::TextureLocation location;
                if (materials.find_texture(polygon.texture, location)) {
                    const auto key = std::make_pair(location.archive_index, location.entry_index);
                    const auto cached = texture_cache.find(key);
                    if (cached != texture_cache.end()) {
                        face.texture_index = cached->second;
                    } else {
                        wad::Texture decoded;
                        material::Error material_error;
                        if (!materials.decode_texture(location, decoded, &material_error)) {
                            set_error(error, "failed to decode texture '" + polygon.texture +
                                             "': " + material_error.message);
                            return false;
                        }
                        RenderTexture render_texture;
                        std::string texture_error;
                        if (!decode_render_texture(decoded, render_texture, texture_error)) {
                            set_error(error, "invalid texture '" + polygon.texture +
                                             "': " + texture_error);
                            return false;
                        }
                        face.texture_index = built.textures.size();
                        built.textures.push_back(std::move(render_texture));
                        texture_cache.emplace(key, face.texture_index);
                    }
                    face.texture_found = true;
                }

                if (polygon_points.size() >
                    static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) -
                    built.vertices.size()) {
                    set_error(error, "render mesh exceeds 32-bit vertex indexing");
                    return false;
                }
                const std::uint32_t first_vertex =
                    static_cast<std::uint32_t>(built.vertices.size());
                const map::Face& source_face = brush.faces[face_index];
                float texture_width = 1.0f;
                float texture_height = 1.0f;
                if (face.texture_found && face.texture_index < built.textures.size()) {
                    const RenderTexture& texture = built.textures[face.texture_index];
                    texture_width = static_cast<float>(texture.width);
                    texture_height = static_cast<float>(texture.height);
                }
                for (map::Vec3 point : polygon_points) {
                    Vec2 uv = project_uv(source_face, point, normal);
                    // MAP texture projection values are measured in texels; OpenGL
                    // sampler coordinates are normalized to the [0, 1] texture range.
                    uv.u /= texture_width;
                    uv.v /= texture_height;
                    built.vertices.push_back({point, normal, uv});
                }
                const std::size_t triangle_index_count = (polygon_points.size() - 2) * 3;
                if (triangle_index_count >
                    static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) -
                    built.indices.size()) {
                    set_error(error, "render mesh exceeds 32-bit index count");
                    return false;
                }
                for (std::uint32_t i = 1; i + 1 < polygon_points.size(); ++i) {
                    built.indices.push_back(first_vertex);
                    built.indices.push_back(first_vertex + i);
                    built.indices.push_back(first_vertex + i + 1);
                }
                face.index_count = static_cast<std::uint32_t>(triangle_index_count);
                built.faces.push_back(std::move(face));
            }
        }
    }
    out = std::move(built);
    if (error) error->message.clear();
    return true;
}

} // namespace goldsrc::renderer
