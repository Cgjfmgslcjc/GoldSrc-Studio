#include "goldsrc/bsp_decompiler.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace goldsrc::renderer {
namespace {
bool fail(Error* error, const std::string& message) {
    if (error) error->message = message;
    return false;
}
std::uint16_t u16(const std::vector<std::uint8_t>& b, std::size_t p) {
    return static_cast<std::uint16_t>(b[p]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(b[p+1]) << 8u);
}
std::int16_t i16(const std::vector<std::uint8_t>& b, std::size_t p) {
    return static_cast<std::int16_t>(u16(b,p));
}
std::uint32_t u32(const std::vector<std::uint8_t>& b, std::size_t p) {
    return static_cast<std::uint32_t>(b[p]) |
           (static_cast<std::uint32_t>(b[p+1]) << 8u) |
           (static_cast<std::uint32_t>(b[p+2]) << 16u) |
           (static_cast<std::uint32_t>(b[p+3]) << 24u);
}
std::int32_t i32(const std::vector<std::uint8_t>& b, std::size_t p) {
    return static_cast<std::int32_t>(u32(b,p));
}
float f32(const std::vector<std::uint8_t>& b, std::size_t p) {
    const std::uint32_t bits=u32(b,p);
    float value=0;
    std::memcpy(&value,&bits,sizeof(value));
    return value;
}
bool range(const std::vector<std::uint8_t>& b, std::size_t p, std::size_t n) {
    return p<=b.size() && n<=b.size()-p;
}
bool lump_records(const bsp::Document& d, bsp::LumpIndex id, std::size_t size,
                  const std::vector<std::uint8_t>*& data, std::size_t& count,
                  Error* error, const char* name) {
    data=&d.lump(id).data;
    if (data->size()%size) return fail(error,std::string("BSP ")+name+" lump has a partial record.");
    count=data->size()/size;
    return true;
}
struct TextureInfo { float axis[2][4]{}; std::int32_t miptex=-1; };
struct Plane { map::Vec3 normal; float distance=0; };
struct BspTexture { std::string name; std::uint32_t width=64,height=64; std::size_t mesh_index=std::numeric_limits<std::size_t>::max(); };
bool decode_textures(const bsp::Document& doc, Mesh& mesh, std::vector<BspTexture>& textures,
                     const material::Library* materials, Error* error) {
    const auto& b=doc.lump(bsp::LumpIndex::Textures).data;
    if (b.empty()) return true;
    if (!range(b,0,4)) return fail(error,"BSP texture lump header is truncated.");
    const auto count=i32(b,0);
    if (count<0 || count>65536 || !range(b,4,static_cast<std::size_t>(count)*4))
        return fail(error,"BSP texture directory is invalid.");
    textures.resize(static_cast<std::size_t>(count));
    for (std::size_t i=0;i<textures.size();++i) {
        const auto offset=i32(b,4+i*4);
        if (offset<0) continue;
        const auto p=static_cast<std::size_t>(offset);
        if (!range(b,p,40)) return fail(error,"BSP mip texture header is out of bounds.");
        auto& t=textures[i];
        std::size_t name_len=0;
        while (name_len<16 && b[p+name_len]) ++name_len;
        t.name.assign(reinterpret_cast<const char*>(b.data()+p),name_len);
        t.width=u32(b,p+16); t.height=u32(b,p+20);
        if (t.width==0 || t.height==0 || t.width>8192 || t.height>8192) continue;
        const std::uint32_t mip0=u32(b,p+24);
        const std::uint64_t pixels=static_cast<std::uint64_t>(t.width)*t.height;
        const std::uint64_t mip_bytes=pixels+pixels/4+pixels/16+pixels/64;
        const bool embedded = mip0!=0 && mip_bytes<=std::numeric_limits<std::size_t>::max() &&
            range(b,p+mip0,static_cast<std::size_t>(mip_bytes)+2);
        if (!embedded) {
            // BSPs may retain the miptex header/name while omitting pixel data.
            // Resolve those named external textures from the WAD archives supplied by the user.
            if (materials && !t.name.empty()) {
                wad::Texture decoded;
                material::Error material_error;
                if (materials->resolve_texture(t.name,decoded,&material_error) &&
                    decoded.width==t.width && decoded.height==t.height &&
                    decoded.indexed_pixels.size()==pixels &&
                    decoded.palette_rgb.size()>=3) {
                    RenderTexture texture;
                    texture.name=t.name; texture.width=t.width; texture.height=t.height;
                    texture.pixels.resize(static_cast<std::size_t>(pixels));
                    const bool masked=t.name[0]=='{';
                    const std::size_t palette_count=decoded.palette_rgb.size()/3;
                    for (std::size_t px=0;px<texture.pixels.size();++px) {
                        const auto index=decoded.indexed_pixels[px];
                        if (index>=palette_count) { texture.pixels.clear(); break; }
                        texture.pixels[px]={decoded.palette_rgb[index*3],decoded.palette_rgb[index*3+1],
                            decoded.palette_rgb[index*3+2],
                            static_cast<std::uint8_t>(masked && index==255 ? 0 : 255)};
                        if (texture.pixels[px].a==0) texture.has_transparency=true;
                    }
                    if (!texture.pixels.empty()) {
                        t.mesh_index=mesh.textures.size();
                        mesh.textures.push_back(std::move(texture));
                    }
                }
            }
            continue;
        }
        const std::size_t palette_pos=p+mip0+static_cast<std::size_t>(mip_bytes);
        const auto palette_count=u16(b,palette_pos);
        if (palette_count==0 || palette_count>256 ||
            !range(b,palette_pos+2,static_cast<std::size_t>(palette_count)*3)) continue;
        RenderTexture texture;
        texture.name=t.name; texture.width=t.width; texture.height=t.height;
        texture.pixels.resize(static_cast<std::size_t>(pixels));
        const auto* indexed=b.data()+p+mip0;
        const auto* palette=b.data()+palette_pos+2;
        const bool masked=!t.name.empty() && t.name[0]=='{';
        for (std::size_t px=0;px<texture.pixels.size();++px) {
            const auto index=indexed[px];
            if (index>=palette_count) return fail(error,"BSP texture pixel references a missing palette entry.");
            texture.pixels[px]={palette[index*3],palette[index*3+1],palette[index*3+2],
                                static_cast<std::uint8_t>(masked && index==255 ? 0 : 255)};
            if (texture.pixels[px].a==0) texture.has_transparency=true;
        }
        t.mesh_index=mesh.textures.size();
        mesh.textures.push_back(std::move(texture));
    }
    return true;
}
}

bool decompile_bsp(const bsp::Document& doc, Mesh& out, Error* error,
                   const material::Library* materials) {
    if (doc.version()!=bsp::kBspVersion30)
        return fail(error,"Only GoldSrc BSP30 files can be decompiled.");
    const std::vector<std::uint8_t>* raw=nullptr;
    std::size_t count=0;
    std::vector<Plane> planes;
    if (!lump_records(doc,bsp::LumpIndex::Planes,20,raw,count,error,"plane")) return false;
    planes.reserve(count);
    for (std::size_t i=0;i<count;++i) {
        const auto p=i*20;
        Plane plane{{f32(*raw,p),f32(*raw,p+4),f32(*raw,p+8)},f32(*raw,p+12)};
        if (!std::isfinite(plane.normal.x)||!std::isfinite(plane.normal.y)||
            !std::isfinite(plane.normal.z)||!std::isfinite(plane.distance))
            return fail(error,"BSP plane contains non-finite values.");
        planes.push_back(plane);
    }
    const auto& vertex_data=doc.lump(bsp::LumpIndex::Vertices).data;
    if (!lump_records(doc,bsp::LumpIndex::Vertices,12,raw,count,error,"vertex")) return false;
    std::vector<map::Vec3> vertices; vertices.reserve(count);
    for(std::size_t i=0;i<count;++i) {
        const auto p=i*12; map::Vec3 v{f32(vertex_data,p),f32(vertex_data,p+4),f32(vertex_data,p+8)};
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))
            return fail(error,"BSP vertex contains non-finite coordinates.");
        vertices.push_back(v);
    }
    const auto& edge_data=doc.lump(bsp::LumpIndex::Edges).data;
    if(!lump_records(doc,bsp::LumpIndex::Edges,4,raw,count,error,"edge")) return false;
    const std::size_t edge_count=count;
    const auto& surf_data=doc.lump(bsp::LumpIndex::SurfEdges).data;
    if(!lump_records(doc,bsp::LumpIndex::SurfEdges,4,raw,count,error,"surfedge")) return false;
    const std::size_t surf_count=count;
    const auto& tex_data=doc.lump(bsp::LumpIndex::TexInfo).data;
    if(!lump_records(doc,bsp::LumpIndex::TexInfo,40,raw,count,error,"texinfo")) return false;
    std::vector<TextureInfo> texinfo(count);
    for(std::size_t i=0;i<count;++i) {
        const auto p=i*40;
        for(int a=0;a<2;++a) for(int c=0;c<4;++c) texinfo[i].axis[a][c]=f32(tex_data,p+(a*4+c)*4);
        texinfo[i].miptex=i32(tex_data,p+32);
    }
    const auto& face_data=doc.lump(bsp::LumpIndex::Faces).data;
    if(!lump_records(doc,bsp::LumpIndex::Faces,20,raw,count,error,"face")) return false;
    const std::size_t face_count=count;
    const auto& model_data=doc.lump(bsp::LumpIndex::Models).data;
    if(!lump_records(doc,bsp::LumpIndex::Models,64,raw,count,error,"model")) return false;
    const std::size_t model_count=count;
    if(model_count==0) return fail(error,"BSP contains no models.");
    Mesh mesh;
    std::vector<BspTexture> textures;
    if(!decode_textures(doc,mesh,textures,materials,error)) return false;

    std::vector<std::size_t> face_model(face_count,0);
    for(std::size_t m=0;m<model_count;++m) {
        const auto p=m*64;
        const auto first=i32(model_data,p+56), number=i32(model_data,p+60);
        if(first<0 || number<0 || static_cast<std::uint64_t>(first)+static_cast<std::uint64_t>(number)>face_count)
            return fail(error,"BSP model references faces outside the face lump.");
        for(std::int32_t f=0;f<number;++f) face_model[static_cast<std::size_t>(first+f)]=m;
    }

    for(std::size_t fi=0;fi<face_count;++fi) {
        const auto p=fi*20;
        const auto plane_index=u16(face_data,p);
        const auto side=i16(face_data,p+2);
        const auto first_edge=i32(face_data,p+4);
        const auto num_edges=i16(face_data,p+8);
        const auto info_index=i16(face_data,p+10);
        if(plane_index>=planes.size() || info_index<0 || static_cast<std::size_t>(info_index)>=texinfo.size() ||
           first_edge<0 || num_edges<3 || static_cast<std::uint64_t>(first_edge)+static_cast<std::uint64_t>(num_edges)>surf_count)
            return fail(error,"BSP face contains an invalid plane, texinfo or surfedge range.");
        const auto& plane=planes[plane_index];
        const auto& ti=texinfo[static_cast<std::size_t>(info_index)];
        map::Vec3 normal=plane.normal;
        if(side) { normal.x=-normal.x; normal.y=-normal.y; normal.z=-normal.z; }
        const float norm=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);
        if(!std::isfinite(norm)||norm<1e-6f) continue;
        normal.x/=norm; normal.y/=norm; normal.z/=norm;
        std::vector<map::Vec3> polygon; polygon.reserve(static_cast<std::size_t>(num_edges));
        for(std::int32_t e=0;e<num_edges;++e) {
            const auto signed_edge=i32(surf_data,(static_cast<std::size_t>(first_edge)+static_cast<std::size_t>(e))*4);
            const std::int64_t edge_index=signed_edge<0 ? -static_cast<std::int64_t>(signed_edge) : signed_edge;
            if(static_cast<std::uint64_t>(edge_index)>=edge_count)
                return fail(error,"BSP face references an edge outside the edge lump.");
            const auto ep=static_cast<std::size_t>(edge_index)*4;
            const auto vindex=u16(edge_data,ep+(signed_edge<0 ? 2 : 0));
            if(vindex>=vertices.size()) return fail(error,"BSP edge references a vertex outside the vertex lump.");
            polygon.push_back(vertices[vindex]);
        }
        if(polygon.size()<3) continue;
        // Determine polygon orientation from its complete boundary, not the
        // first three vertices: BSP faces may begin with collinear surfedges.
        // Newell's method remains stable for such polygons.
        map::Vec3 polygon_normal{};
        for (std::size_t i=0;i<polygon.size();++i) {
            const auto& a=polygon[i];
            const auto& b=polygon[(i+1)%polygon.size()];
            polygon_normal.x += (a.y-b.y)*(a.z+b.z);
            polygon_normal.y += (a.z-b.z)*(a.x+b.x);
            polygon_normal.z += (a.x-b.x)*(a.y+b.y);
        }
        const float polygon_area_normal =
            polygon_normal.x*normal.x + polygon_normal.y*normal.y + polygon_normal.z*normal.z;
        const float polygon_normal_length = std::sqrt(
            polygon_normal.x*polygon_normal.x +
            polygon_normal.y*polygon_normal.y +
            polygon_normal.z*polygon_normal.z);
        if (!std::isfinite(polygon_normal_length) || polygon_normal_length < 1e-5f ||
            std::fabs(polygon_area_normal) < polygon_normal_length * 1e-5f)
            continue;
        const bool reverse_winding = polygon_area_normal < 0.0f;

        // Choose a non-collinear fan origin. Starting at polygon[0] can create
        // zero-area triangles when the first BSP surfedges lie on one line.
        std::size_t fan_origin = 0;
        float best_area = 0.0f;
        for (std::size_t i=0;i<polygon.size();++i) {
            const auto& a=polygon[i];
            const auto& b=polygon[(i+1)%polygon.size()];
            const auto& c=polygon[(i+2)%polygon.size()];
            const float abx=b.x-a.x, aby=b.y-a.y, abz=b.z-a.z;
            const float acx=c.x-a.x, acy=c.y-a.y, acz=c.z-a.z;
            const float cx=aby*acz-abz*acy;
            const float cy=abz*acx-abx*acz;
            const float cz=abx*acy-aby*acx;
            const float area=std::fabs(cx*normal.x+cy*normal.y+cz*normal.z);
            if (area>best_area) { best_area=area; fan_origin=i; }
        }
        if (best_area < 1e-5f) continue;
        std::size_t texture_index=std::numeric_limits<std::size_t>::max();
        std::uint32_t tw=64,th=64;
        std::string texture_name="missing";
        if(ti.miptex>=0 && static_cast<std::size_t>(ti.miptex)<textures.size()) {
            const auto& t=textures[static_cast<std::size_t>(ti.miptex)];
            texture_name=t.name.empty() ? "missing" : t.name;
            tw=t.width; th=t.height; texture_index=t.mesh_index;
        }
        RenderFace face;
        face.texture_name=texture_name;
        face.entity_index=face_model[fi];
        face.brush_index=face_model[fi];
        face.face_index=fi;
        face.texture_index=texture_index;
        face.texture_found=texture_index<mesh.textures.size();
        face.first_index=static_cast<std::uint32_t>(mesh.indices.size());
        for(std::size_t k=1;k+1<polygon.size();++k) {
            const auto& p0=polygon[fan_origin];
            const auto& p1=polygon[(fan_origin+k)%polygon.size()];
            const auto& p2=polygon[(fan_origin+k+1)%polygon.size()];
            const float abx=p1.x-p0.x, aby=p1.y-p0.y, abz=p1.z-p0.z;
            const float acx=p2.x-p0.x, acy=p2.y-p0.y, acz=p2.z-p0.z;
            const float cx=aby*acz-abz*acy;
            const float cy=abz*acx-abx*acz;
            const float cz=abx*acy-aby*acx;
            if (std::fabs(cx*normal.x+cy*normal.y+cz*normal.z) < 1e-5f) continue;
            map::Vec3 tri[3] = {p0,p1,p2};
            if (reverse_winding) std::swap(tri[1],tri[2]);
            for(const auto& v:tri) {
                const float u=(ti.axis[0][0]*v.x+ti.axis[0][1]*v.y+ti.axis[0][2]*v.z+ti.axis[0][3])/static_cast<float>(tw);
                const float vv=(ti.axis[1][0]*v.x+ti.axis[1][1]*v.y+ti.axis[1][2]*v.z+ti.axis[1][3])/static_cast<float>(th);
                mesh.vertices.push_back({v,normal,{u,vv}});
                mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()-1));
            }
        }
        face.index_count=static_cast<std::uint32_t>(mesh.indices.size()-face.first_index);
        if(face.index_count) mesh.faces.push_back(std::move(face));
    }
    if(mesh.vertices.empty()) return fail(error,"BSP contains no renderable polygon surfaces.");
    out=std::move(mesh);
    if(error) error->message.clear();
    return true;
}
} // namespace goldsrc::renderer
