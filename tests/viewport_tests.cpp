#include "goldsrc/viewport.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace goldsrc::renderer;

int main() {
    Camera defaults;
    Mat4 default_matrix;
    ViewportError default_error;
    assert(build_view_projection(defaults,1280,720,default_matrix,&default_error));

    Camera camera;
    camera.position={0,0,10};
    camera.target={0,0,0};
    camera.up={0,1,0};

    Mat4 view_projection;
    ViewportError error;
    assert(build_view_projection(camera,800,600,view_projection,&error));
    assert(std::isfinite(view_projection.values[0]));
    assert(view_projection.values[0] > 0.0f);

    Ray center_ray;
    assert(make_screen_ray(camera,800,600,400,300,center_ray,&error));
    assert(std::abs(center_ray.direction.x)<1e-5f);
    assert(std::abs(center_ray.direction.y)<1e-5f);
    assert(center_ray.direction.z < -0.999f);

    Mesh mesh;
    mesh.vertices={
        {{-1,-1,0},{0,0,1},{0,0}},
        {{ 1,-1,0},{0,0,1},{1,0}},
        {{ 1, 1,0},{0,0,1},{1,1}},
        {{-1, 1,0},{0,0,1},{0,1}}
    };
    mesh.indices={0,1,2,0,2,3};
    RenderFace face;
    face.first_index=0;
    face.index_count=6;
    mesh.faces.push_back(face);

    PickHit hit;
    assert(pick_mesh(mesh,center_ray,hit,&error));
    assert(hit.hit);
    assert(hit.face_index==0);
    assert(std::abs(hit.distance-10.0f)<1e-4f);
    assert(std::abs(hit.position.z)<1e-4f);

    Ray miss_ray;
    assert(make_screen_ray(camera,800,600,0,0,miss_ray,&error));
    assert(pick_mesh(mesh,miss_ray,hit,&error));
    assert(!hit.hit);

    Camera invalid=camera;
    invalid.target=invalid.position;
    assert(!build_view_projection(invalid,800,600,view_projection,&error));
    assert(!make_screen_ray(camera,0,600,10,10,center_ray,&error));

    mesh.faces[0].index_count=4;
    assert(!pick_mesh(mesh,center_ray,hit,&error));

    std::cout << "Viewport tests passed\n";
    return 0;
}
