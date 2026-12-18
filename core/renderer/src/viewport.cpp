#include "goldsrc/viewport.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace goldsrc::renderer {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kEpsilon = 1e-7f;

Vec3 add(Vec3 a, Vec3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x*s, a.y*s, a.z*s}; }
float dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
float length(Vec3 a) { return std::sqrt(dot(a,a)); }
bool finite(Vec3 a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}
bool normalize(Vec3 value, Vec3& out) {
    const float magnitude = length(value);
    if (!std::isfinite(magnitude) || magnitude <= kEpsilon) return false;
    out = mul(value, 1.0f/magnitude);
    return finite(out);
}
void set_error(ViewportError* error, const char* message) {
    if (error) error->message = message;
}
bool valid_camera(const Camera& camera) {
    return finite(camera.position) && finite(camera.target) && finite(camera.up) &&
           std::isfinite(camera.vertical_fov_degrees) &&
           camera.vertical_fov_degrees > 1.0f && camera.vertical_fov_degrees < 179.0f &&
           std::isfinite(camera.near_clip) && std::isfinite(camera.far_clip) &&
           camera.near_clip > 0.0f && camera.far_clip > camera.near_clip;
}
bool camera_basis(const Camera& camera, Vec3& forward, Vec3& right, Vec3& up) {
    if (!normalize(sub(camera.target, camera.position), forward)) return false;
    if (!normalize(cross(forward, camera.up), right)) return false;
    return normalize(cross(right, forward), up);
}
Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 result;
    for (std::size_t column=0; column<4; ++column) {
        for (std::size_t row=0; row<4; ++row) {
            float value=0;
            for (std::size_t k=0; k<4; ++k)
                value += a.values[k*4+row]*b.values[column*4+k];
            result.values[column*4+row]=value;
        }
    }
    return result;
}
bool ray_triangle(Vec3 origin, Vec3 direction, Vec3 a, Vec3 b, Vec3 c,
                  float& distance) {
    const Vec3 edge1=sub(b,a), edge2=sub(c,a);
    const Vec3 p=cross(direction,edge2);
    const float determinant=dot(edge1,p);
    if (std::abs(determinant) <= kEpsilon) return false;
    const float inverse=1.0f/determinant;
    const Vec3 t=sub(origin,a);
    const float u=dot(t,p)*inverse;
    if (u < 0.0f || u > 1.0f) return false;
    const Vec3 q=cross(t,edge1);
    const float v=dot(direction,q)*inverse;
    if (v < 0.0f || u+v > 1.0f) return false;
    const float hit_distance=dot(edge2,q)*inverse;
    if (hit_distance < 0.0f || !std::isfinite(hit_distance)) return false;
    distance=hit_distance;
    return true;
}

} // namespace

bool build_view_projection(const Camera& camera, std::uint32_t width,
                           std::uint32_t height, Mat4& out, ViewportError* error) {
    if (!valid_camera(camera) || width == 0 || height == 0) {
        set_error(error, "invalid camera parameters or zero-sized viewport");
        return false;
    }
    Vec3 forward, right, up;
    if (!camera_basis(camera, forward, right, up)) {
        set_error(error, "camera direction and up vector do not define a stable basis");
        return false;
    }

    Mat4 view;
    view.values[0]=right.x; view.values[4]=right.y; view.values[8]=right.z;
    view.values[1]=up.x; view.values[5]=up.y; view.values[9]=up.z;
    view.values[2]=-forward.x; view.values[6]=-forward.y; view.values[10]=-forward.z;
    view.values[12]=-dot(right,camera.position);
    view.values[13]=-dot(up,camera.position);
    view.values[14]=dot(forward,camera.position);
    view.values[15]=1.0f;

    const float aspect=static_cast<float>(width)/static_cast<float>(height);
    const float f=1.0f/std::tan(camera.vertical_fov_degrees*kPi/360.0f);
    Mat4 projection;
    projection.values[0]=f/aspect;
    projection.values[5]=f;
    projection.values[10]=(camera.far_clip+camera.near_clip)/
                          (camera.near_clip-camera.far_clip);
    projection.values[11]=-1.0f;
    projection.values[14]=(2.0f*camera.far_clip*camera.near_clip)/
                          (camera.near_clip-camera.far_clip);
    out=multiply(projection,view);
    if (error) error->message.clear();
    return true;
}

bool make_screen_ray(const Camera& camera, std::uint32_t width,
                     std::uint32_t height, float pixel_x, float pixel_y,
                     Ray& out, ViewportError* error) {
    if (!valid_camera(camera) || width == 0 || height == 0 ||
        !std::isfinite(pixel_x) || !std::isfinite(pixel_y)) {
        set_error(error, "invalid camera, viewport dimensions or screen coordinate");
        return false;
    }
    Vec3 forward, right, up;
    if (!camera_basis(camera,forward,right,up)) {
        set_error(error, "camera direction and up vector do not define a stable basis");
        return false;
    }
    const float ndc_x=2.0f*pixel_x/static_cast<float>(width)-1.0f;
    const float ndc_y=1.0f-2.0f*pixel_y/static_cast<float>(height);
    const float tangent=std::tan(camera.vertical_fov_degrees*kPi/360.0f);
    const float aspect=static_cast<float>(width)/static_cast<float>(height);
    Vec3 direction=add(forward,add(mul(right,ndc_x*tangent*aspect),
                                   mul(up,ndc_y*tangent)));
    if (!normalize(direction,direction)) {
        set_error(error, "screen ray direction is degenerate");
        return false;
    }
    out={camera.position,direction};
    if (error) error->message.clear();
    return true;
}

bool pick_mesh(const Mesh& mesh, const Ray& ray, PickHit& out, ViewportError* error) {
    Vec3 direction;
    if (!finite(ray.origin) || !normalize(ray.direction,direction)) {
        set_error(error, "ray origin or direction is invalid");
        return false;
    }
    PickHit nearest;
    float nearest_distance=std::numeric_limits<float>::infinity();
    for (std::size_t face_index=0; face_index<mesh.faces.size(); ++face_index) {
        const RenderFace& face=mesh.faces[face_index];
        const std::uint64_t end=static_cast<std::uint64_t>(face.first_index)+face.index_count;
        if (face.index_count%3 != 0 || end>mesh.indices.size()) {
            set_error(error, "mesh face contains an invalid triangle index range");
            return false;
        }
        for (std::uint32_t offset=0; offset<face.index_count; offset+=3) {
            const std::uint32_t ia=mesh.indices[face.first_index+offset];
            const std::uint32_t ib=mesh.indices[face.first_index+offset+1];
            const std::uint32_t ic=mesh.indices[face.first_index+offset+2];
            if (ia>=mesh.vertices.size() || ib>=mesh.vertices.size() || ic>=mesh.vertices.size()) {
                set_error(error, "mesh triangle references a vertex outside the vertex array");
                return false;
            }
            const Vec3 a{mesh.vertices[ia].position.x,mesh.vertices[ia].position.y,
                         mesh.vertices[ia].position.z};
            const Vec3 b{mesh.vertices[ib].position.x,mesh.vertices[ib].position.y,
                         mesh.vertices[ib].position.z};
            const Vec3 c{mesh.vertices[ic].position.x,mesh.vertices[ic].position.y,
                         mesh.vertices[ic].position.z};
            if (!finite(a)||!finite(b)||!finite(c)) {
                set_error(error, "mesh contains a non-finite vertex position");
                return false;
            }
            float distance=0;
            if (ray_triangle(ray.origin,direction,a,b,c,distance) &&
                distance<nearest_distance) {
                nearest_distance=distance;
                nearest.hit=true;
                nearest.face_index=face_index;
                nearest.triangle_first_index=face.first_index+offset;
                nearest.distance=distance;
                nearest.position=add(ray.origin,mul(direction,distance));
            }
        }
    }
    out=nearest;
    if (error) error->message.clear();
    return true;
}

} // namespace goldsrc::renderer
