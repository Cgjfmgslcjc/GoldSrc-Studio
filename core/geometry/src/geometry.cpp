#include "goldsrc/geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace goldsrc::geometry {
namespace {

constexpr std::size_t kMaximumBrushFaces = 64;

struct DVec3 {
    double x = 0;
    double y = 0;
    double z = 0;
};

DVec3 to_double(const map::Vec3& v) { return {v.x, v.y, v.z}; }
DVec3 add(DVec3 a, DVec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
DVec3 sub(DVec3 a, DVec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
DVec3 mul(DVec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(DVec3 a, DVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
DVec3 cross(DVec3 a, DVec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double length(DVec3 v) { return std::sqrt(dot(v, v)); }

struct Plane {
    DVec3 normal;
    double distance = 0;
};

struct Candidate {
    DVec3 point;
    std::vector<std::size_t> on_planes;
};

struct BuildResult {
    BrushMesh mesh;
    std::size_t score = 0;
    bool valid = false;
};

void set_error(Error* error, const std::string& message) {
    if (error) error->message = message;
}

bool near(DVec3 a, DVec3 b, double epsilon) {
    return length(sub(a, b)) <= epsilon;
}

bool intersect_three(const Plane& a, const Plane& b, const Plane& c,
                     DVec3& point) {
    const DVec3 bc = cross(b.normal, c.normal);
    const double determinant = dot(a.normal, bc);
    if (std::abs(determinant) < 1e-9) return false;
    const DVec3 numerator = add(add(mul(bc, a.distance),
                                    mul(cross(c.normal, a.normal), b.distance)),
                                mul(cross(a.normal, b.normal), c.distance));
    point = mul(numerator, 1.0 / determinant);
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

BuildResult build_with_orientation(const std::vector<Plane>& planes,
                                   const map::Brush& brush,
                                   double epsilon, bool inside_is_negative) {
    BuildResult result;
    std::vector<std::vector<DVec3>> face_points(planes.size());
    std::vector<DVec3> unique_vertices;

    for (std::size_t i = 0; i < planes.size(); ++i) {
        for (std::size_t j = i + 1; j < planes.size(); ++j) {
            for (std::size_t k = j + 1; k < planes.size(); ++k) {
                DVec3 point;
                if (!intersect_three(planes[i], planes[j], planes[k], point)) continue;

                bool inside = true;
                for (const Plane& plane : planes) {
                    const double signed_distance = dot(plane.normal, point) - plane.distance;
                    if (inside_is_negative ? signed_distance > epsilon
                                           : signed_distance < -epsilon) {
                        inside = false;
                        break;
                    }
                }
                if (!inside) continue;

                for (std::size_t p = 0; p < planes.size(); ++p) {
                    if (std::abs(dot(planes[p].normal, point) - planes[p].distance) <= epsilon * 2.0) {
                        auto& points = face_points[p];
                        if (std::none_of(points.begin(), points.end(),
                                         [&](DVec3 existing) { return near(existing, point, epsilon); })) {
                            points.push_back(point);
                        }
                    }
                }
                if (std::none_of(unique_vertices.begin(), unique_vertices.end(),
                                 [&](DVec3 existing) { return near(existing, point, epsilon); })) {
                    unique_vertices.push_back(point);
                }
            }
        }
    }

    for (const auto& points : face_points) {
        if (points.size() < 3) return result;
    }

    result.mesh.vertices.reserve(unique_vertices.size());
    for (DVec3 v : unique_vertices) {
        result.mesh.vertices.push_back({static_cast<float>(v.x),
                                        static_cast<float>(v.y),
                                        static_cast<float>(v.z)});
    }

    result.mesh.faces.reserve(planes.size());
    for (std::size_t i = 0; i < planes.size(); ++i) {
        const auto& points = face_points[i];
        DVec3 center{};
        for (DVec3 p : points) center = add(center, p);
        center = mul(center, 1.0 / static_cast<double>(points.size()));

        const DVec3 n = planes[i].normal;
        const DVec3 reference = std::abs(n.z) < 0.9 ? DVec3{0, 0, 1} : DVec3{0, 1, 0};
        DVec3 u = cross(reference, n);
        const double u_length = length(u);
        if (u_length < 1e-9) return BuildResult{};
        u = mul(u, 1.0 / u_length);
        const DVec3 v = cross(n, u);

        std::vector<DVec3> ordered = points;
        std::sort(ordered.begin(), ordered.end(), [&](DVec3 lhs, DVec3 rhs) {
            const DVec3 ld = sub(lhs, center);
            const DVec3 rd = sub(rhs, center);
            const double la = std::atan2(dot(ld, v), dot(ld, u));
            const double ra = std::atan2(dot(rd, v), dot(rd, u));
            return la < ra;
        });

        Polygon polygon;
        polygon.texture = brush.faces[i].texture;
        polygon.indices.reserve(ordered.size());
        for (DVec3 point : ordered) {
            std::size_t index = 0;
            while (index < unique_vertices.size() &&
                   !near(unique_vertices[index], point, epsilon)) ++index;
            if (index == unique_vertices.size()) return BuildResult{};
            polygon.indices.push_back(static_cast<std::uint32_t>(index));
        }
        if (!inside_is_negative) {
            // The input planes point inward; normalize output winding to outward-facing.
            std::reverse(polygon.indices.begin(), polygon.indices.end());
        }
        result.score += polygon.indices.size();
        result.mesh.faces.push_back(std::move(polygon));
    }

    result.valid = result.mesh.vertices.size() >= 4;
    return result;
}

} // namespace

bool build_convex_brush(const map::Brush& brush, BrushMesh& out,
                        Error* error, float epsilon) {
    if (brush.faces.size() < 4) {
        set_error(error, "a convex brush needs at least four faces");
        return false;
    }
    if (brush.faces.size() > kMaximumBrushFaces) {
        set_error(error, "brush exceeds the face-count safety limit");
        return false;
    }
    if (!std::isfinite(epsilon) || epsilon <= 0) {
        set_error(error, "geometry epsilon must be finite and positive");
        return false;
    }

    std::vector<Plane> planes;
    planes.reserve(brush.faces.size());
    DVec3 reference_center{};
    std::size_t reference_count = 0;
    for (const map::Face& face : brush.faces) {
        for (const map::Vec3& point : face.points) {
            reference_center = add(reference_center, to_double(point));
            ++reference_count;
        }
    }
    if (reference_count == 0) {
        set_error(error, "brush contains no face points");
        return false;
    }
    reference_center = mul(reference_center, 1.0 / static_cast<double>(reference_count));

    for (const map::Face& face : brush.faces) {
        const DVec3 a = to_double(face.points[0]);
        const DVec3 b = to_double(face.points[1]);
        const DVec3 c = to_double(face.points[2]);
        DVec3 normal = cross(sub(b, a), sub(c, a));
        const double magnitude = length(normal);
        if (!std::isfinite(magnitude) || magnitude < 1e-8) {
            set_error(error, "brush contains a degenerate face plane");
            return false;
        }
        normal = mul(normal, 1.0 / magnitude);
        planes.push_back({normal, dot(normal, a)});
    }

    BuildResult best;
    // Face point order is only a plane-orientation hint; exporters may choose
    // either side independently. For small and medium brushes, test the
    // unique half-space assignments (global inversion is equivalent) and
    // retain the best closed convex result. This also handles MAP exporters
    // whose three plane-defining points are far outside the visible face.
    if (planes.size() <= 12) {
        const std::uint64_t combinations = std::uint64_t{1} << (planes.size() - 1);
        for (std::uint64_t mask = 0; mask < combinations; ++mask) {
            std::vector<Plane> oriented = planes;
            for (std::size_t i = 1; i < oriented.size(); ++i) {
                if ((mask & (std::uint64_t{1} << (i - 1))) != 0) {
                    oriented[i].normal = mul(oriented[i].normal, -1.0);
                    oriented[i].distance = -oriented[i].distance;
                }
            }
            BuildResult candidate = build_with_orientation(oriented, brush, epsilon, true);
            if (candidate.valid && (!best.valid || candidate.score > best.score))
                best = std::move(candidate);
        }
    } else {
        // Avoid exponential work on unusually complex brushes. Use the
        // average of the defining points as a conservative orientation hint.
        for (Plane& plane : planes) {
            if (dot(plane.normal, reference_center) - plane.distance > 0.0) {
                plane.normal = mul(plane.normal, -1.0);
                plane.distance = -plane.distance;
            }
        }
        best = build_with_orientation(planes, brush, epsilon, true);
    }
    if (!best.valid) {
        set_error(error, "brush planes do not enclose a valid convex solid with consistent winding");
        return false;
    }

    out = std::move(best.mesh);
    if (error) error->message.clear();
    return true;
}

} // namespace goldsrc::geometry
