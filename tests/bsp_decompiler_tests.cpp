#include "goldsrc/bsp_decompiler.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
void put16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t v) {
    b[p]=static_cast<std::uint8_t>(v); b[p+1]=static_cast<std::uint8_t>(v>>8u);
}
void put32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t v) {
    for(int i=0;i<4;++i) b[p+i]=static_cast<std::uint8_t>(v>>(i*8));
}
void putf(std::vector<std::uint8_t>& b,std::size_t p,float v) {
    std::uint32_t bits=0; __builtin_memcpy(&bits,&v,sizeof(v)); put32(b,p,bits);
}
goldsrc::bsp::Document tetrahedron() {
    using goldsrc::bsp::LumpIndex;
    goldsrc::bsp::Document d;
    auto& v=d.lump(LumpIndex::Vertices).data;
    v.resize(4*12);
    const float points[4][3]={{0,0,0},{64,0,0},{0,64,0},{0,0,64}};
    for(int i=0;i<4;++i) for(int a=0;a<3;++a) putf(v,i*12+a*4,points[i][a]);
    auto& e=d.lump(LumpIndex::Edges).data;
    const std::uint16_t face_vertices[4][3]={{0,2,1},{0,1,3},{1,2,3},{2,0,3}};
    e.resize(12*4);
    auto& se=d.lump(LumpIndex::SurfEdges).data; se.resize(12*4);
    for(int f=0;f<4;++f) for(int s=0;s<3;++s) {
        const int id=f*3+s;
        put16(e,id*4,face_vertices[f][s]);
        put16(e,id*4+2,face_vertices[f][(s+1)%3]);
        put32(se,id*4,static_cast<std::uint32_t>(id));
    }
    auto& p=d.lump(LumpIndex::Planes).data; p.resize(4*20);
    const float normals[4][3]={{0,0,-1},{0,-1,0},{1,1,1},{-1,0,0}};
    for(int i=0;i<4;++i) {
        for(int a=0;a<3;++a) putf(p,i*20+a*4,normals[i][a]);
        putf(p,i*20+12,0);
    }
    auto& ti=d.lump(LumpIndex::TexInfo).data; ti.resize(40);
    putf(ti,0,1); putf(ti,20,1); put32(ti,32,0xffffffffu);
    auto& faces=d.lump(LumpIndex::Faces).data; faces.resize(4*20);
    for(int i=0;i<4;++i) {
        put16(faces,i*20,static_cast<std::uint16_t>(i));
        put32(faces,i*20+4,static_cast<std::uint32_t>(i*3));
        put16(faces,i*20+8,3); put16(faces,i*20+10,0);
    }
    auto& model=d.lump(LumpIndex::Models).data; model.resize(64);
    put32(model,56,0); put32(model,60,4);
    return d;
}
}
int main() {
    auto bsp=tetrahedron();
    goldsrc::renderer::Mesh mesh;
    goldsrc::renderer::Error error;
    assert(goldsrc::renderer::decompile_bsp(bsp,mesh,&error));
    assert(mesh.faces.size()==4);
    assert(mesh.vertices.size()==12);
    assert(mesh.indices.size()==12);
    assert(mesh.textures.empty());
    for(const auto& face:mesh.faces) {
        assert(face.brush_index==0);
        assert(face.index_count==3);
        const auto& a=mesh.vertices[mesh.indices[face.first_index]];
        const auto& b=mesh.vertices[mesh.indices[face.first_index+1]];
        const auto& c=mesh.vertices[mesh.indices[face.first_index+2]];
        const float abx=b.position.x-a.position.x, aby=b.position.y-a.position.y, abz=b.position.z-a.position.z;
        const float acx=c.position.x-a.position.x, acy=c.position.y-a.position.y, acz=c.position.z-a.position.z;
        const float nx=aby*acz-abz*acy, ny=abz*acx-abx*acz, nz=abx*acy-aby*acx;
        assert(nx*a.normal.x+ny*a.normal.y+nz*a.normal.z > 0.0f);
    }
    // A BSP face whose surfedge order opposes its oriented plane must be
    // corrected before GPU back-face culling is applied.
    auto reversed=tetrahedron();
    put16(reversed.lump(goldsrc::bsp::LumpIndex::Faces).data,2,1);
    assert(goldsrc::renderer::decompile_bsp(reversed,mesh,&error));
    const auto& reversed_face=mesh.faces.front();
    const auto& ra=mesh.vertices[mesh.indices[reversed_face.first_index]];
    const auto& rb=mesh.vertices[mesh.indices[reversed_face.first_index+1]];
    const auto& rc=mesh.vertices[mesh.indices[reversed_face.first_index+2]];
    const float rnx=(rb.position.y-ra.position.y)*(rc.position.z-ra.position.z)-
                    (rb.position.z-ra.position.z)*(rc.position.y-ra.position.y);
    const float rny=(rb.position.z-ra.position.z)*(rc.position.x-ra.position.x)-
                    (rb.position.x-ra.position.x)*(rc.position.z-ra.position.z);
    const float rnz=(rb.position.x-ra.position.x)*(rc.position.y-ra.position.y)-
                    (rb.position.y-ra.position.y)*(rc.position.x-ra.position.x);
    assert(rnx*ra.normal.x+rny*ra.normal.y+rnz*ra.normal.z > 0.0f);

    auto broken=tetrahedron();
    auto& surf=broken.lump(goldsrc::bsp::LumpIndex::SurfEdges).data;
    put32(surf,0,0x7fffffffu);
    assert(!goldsrc::renderer::decompile_bsp(broken,mesh,&error));
    assert(!error.message.empty());
    std::cout << "BSP decompiler tests passed\n";
}
