#include "goldsrc/renderer.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace goldsrc;

static map::Face face(map::Vec3 a, map::Vec3 b, map::Vec3 c, const char* texture) {
    map::Face f;
    f.points[0]=a; f.points[1]=b; f.points[2]=c; f.texture=texture;
    return f;
}

static void put_u16(std::vector<std::uint8_t>& b, std::size_t p, std::uint16_t v) {
    b[p]=static_cast<std::uint8_t>(v); b[p+1]=static_cast<std::uint8_t>(v>>8u);
}
static void put_u32(std::vector<std::uint8_t>& b, std::size_t p, std::uint32_t v) {
    for(unsigned i=0;i<4;++i) b[p+i]=static_cast<std::uint8_t>(v>>(i*8u));
}
static std::vector<std::uint8_t> make_masked_wad() {
    constexpr std::uint32_t lump=12;
    constexpr std::uint32_t lump_size=40+256+64+16+4+2+768;
    constexpr std::uint32_t directory=lump+lump_size;
    std::vector<std::uint8_t> b(directory+32,0);
    b[0]='W'; b[1]='A'; b[2]='D'; b[3]='3';
    put_u32(b,4,1); put_u32(b,8,directory);
    const std::string name="{MASK";
    for(std::size_t i=0;i<name.size();++i) b[lump+i]=static_cast<std::uint8_t>(name[i]);
    put_u32(b,lump+16,16); put_u32(b,lump+20,16);
    put_u32(b,lump+24,40); put_u32(b,lump+28,296);
    put_u32(b,lump+32,360); put_u32(b,lump+36,376);
    for(std::size_t i=0;i<256;++i) b[lump+40+i]=255;
    for(std::size_t i=296;i<380;++i) b[lump+i]=255;
    put_u16(b,lump+380,256);
    for(std::size_t i=0;i<768;++i) b[lump+382+i]=static_cast<std::uint8_t>(i%256);
    put_u32(b,directory,lump); put_u32(b,directory+4,lump_size);
    put_u32(b,directory+8,lump_size);
    b[directory+12]=wad::kMipTextureType;
    for(std::size_t i=0;i<name.size();++i) b[directory+16+i]=static_cast<std::uint8_t>(name[i]);
    return b;
}

int main() {
    map::Brush cube;
    cube.faces.push_back(face({1,-1,-1},{1,1,-1},{1,1,1},"{MASK"));
    cube.faces.push_back(face({-1,-1,-1},{-1,-1,1},{-1,1,1},"MISSING"));
    cube.faces.push_back(face({-1,1,-1},{-1,1,1},{1,1,1},"{MASK"));
    cube.faces.push_back(face({-1,-1,-1},{1,-1,-1},{1,-1,1},"MISSING"));
    cube.faces.push_back(face({-1,-1,1},{1,-1,1},{1,1,1},"MISSING"));
    cube.faces.push_back(face({-1,-1,-1},{-1,1,-1},{1,1,-1},"MISSING"));

    // Exercise explicit Valve 220 projection on the textured face.
    auto& mapped = cube.faces[0];
    mapped.mapping=map::TextureMapping::Valve220;
    mapped.u_axis[0]=1; mapped.u_axis[1]=0; mapped.u_axis[2]=0; mapped.u_axis[3]=8;
    mapped.v_axis[0]=0; mapped.v_axis[1]=1; mapped.v_axis[2]=0; mapped.v_axis[3]=4;
    mapped.scale_u=2; mapped.scale_v=4;

    map::Document document;
    map::Entity entity;
    entity.brushes.push_back(cube);
    document.entities.push_back(entity);

    material::Library materials;
    material::Error material_error;
    assert(materials.add_wad("masked.wad",make_masked_wad(),&material_error));

    renderer::Mesh mesh;
    renderer::Error error;
    assert(renderer::build_map_mesh(document,materials,mesh,&error));
    assert(mesh.faces.size()==6);
    assert(mesh.vertices.size()==24);
    assert(mesh.indices.size()==36);
    assert(mesh.faces[0].texture_found);
    assert(!mesh.faces[1].texture_found);
    assert(mesh.faces[1].texture_index==std::numeric_limits<std::size_t>::max());
    assert(mesh.faces[2].texture_found);
    assert(mesh.faces[0].texture_index==mesh.faces[2].texture_index);
    assert(mesh.textures.size()==1);
    assert(mesh.textures[0].name=="{MASK");
    assert(mesh.textures[0].has_transparency);
    assert(mesh.textures[0].pixels.size()==256);
    assert(mesh.textures[0].pixels[0].a==0);

    const auto& first_face=mesh.faces[0];
    assert(first_face.index_count==6);
    const auto& first_vertex=mesh.vertices[0];
    // MAP projection is in texels; the GPU receives normalized sampler UVs.
    assert(first_vertex.uv.u==4.5f/16.0f || first_vertex.uv.u==3.5f/16.0f);
    assert(first_vertex.uv.v==0.75f/16.0f || first_vertex.uv.v==1.25f/16.0f);

    // An invalid brush must fail without replacing the caller's previous mesh.
    const std::size_t previous_vertices=mesh.vertices.size();
    map::Document invalid_document;
    map::Entity invalid_entity;
    map::Brush invalid_brush;
    invalid_brush.faces.push_back(face({0,0,0},{1,0,0},{2,0,0},"BAD"));
    invalid_entity.brushes.push_back(invalid_brush);
    invalid_document.entities.push_back(invalid_entity);
    assert(!renderer::build_map_mesh(invalid_document,materials,mesh,&error));
    assert(mesh.vertices.size()==previous_vertices);

    std::cout << "Renderer tests passed\n";
    return 0;
}
