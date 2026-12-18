#include "goldsrc/material.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

using namespace goldsrc;

static void put_u16(std::vector<std::uint8_t>& b, std::size_t p, std::uint16_t v) {
    b[p] = static_cast<std::uint8_t>(v & 255u);
    b[p + 1] = static_cast<std::uint8_t>(v >> 8u);
}
static void put_u32(std::vector<std::uint8_t>& b, std::size_t p, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[p + i] = static_cast<std::uint8_t>(v >> (i * 8u));
}

static std::vector<std::uint8_t> make_wad(const std::string& texture_name,
                                          std::uint8_t first_pixel) {
    constexpr std::uint32_t lump_offset = 12;
    constexpr std::uint32_t lump_size = 40 + 256 + 64 + 16 + 4 + 2 + 768;
    constexpr std::uint32_t directory_offset = lump_offset + lump_size;
    std::vector<std::uint8_t> b(directory_offset + 32, 0);
    b[0]='W'; b[1]='A'; b[2]='D'; b[3]='3';
    put_u32(b, 4, 1); put_u32(b, 8, directory_offset);
    for (std::size_t i=0; i<texture_name.size() && i<15; ++i)
        b[lump_offset+i]=static_cast<std::uint8_t>(texture_name[i]);
    put_u32(b, lump_offset+16, 16); put_u32(b, lump_offset+20, 16);
    put_u32(b, lump_offset+24, 40); put_u32(b, lump_offset+28, 296);
    put_u32(b, lump_offset+32, 360); put_u32(b, lump_offset+36, 376);
    for (std::size_t i=0; i<256; ++i) b[lump_offset+40+i]=1;
    b[lump_offset+40]=first_pixel;
    for (std::size_t i=296; i<380; ++i) b[lump_offset+i]=1;
    put_u16(b, lump_offset+380, 256);
    for (std::size_t i=0; i<768; ++i) b[lump_offset+382+i]=static_cast<std::uint8_t>(i%256);
    put_u32(b, directory_offset, lump_offset);
    put_u32(b, directory_offset+4, lump_size);
    put_u32(b, directory_offset+8, lump_size);
    b[directory_offset+12]=wad::kMipTextureType;
    for (std::size_t i=0; i<texture_name.size() && i<15; ++i)
        b[directory_offset+16+i]=static_cast<std::uint8_t>(texture_name[i]);
    return b;
}

int main() {
    material::Library library;
    material::Error error;
    assert(library.add_wad("base.wad", make_wad("STONE", 3), &error));
    assert(library.add_wad("override.wad", make_wad("stone", 7), &error));
    assert(library.archive_count() == 2);

    material::TextureLocation location;
    assert(library.find_texture("StOnE", location));
    assert(location.archive_index == 1);
    assert(library.archive_name(location.archive_index) == "override.wad");

    wad::Texture texture;
    assert(library.resolve_texture("STONE", texture, &error));
    assert(texture.name == "stone");
    assert(texture.indexed_pixels.front() == 7);
    assert(texture.palette_rgb.size() == 768);

    assert(!library.find_texture("MISSING", location));
    assert(!library.resolve_texture("MISSING", texture, &error));
    assert(!error.message.empty());

    map::Document document;
    map::Entity entity;
    map::Brush brush;
    map::Face face;
    face.texture = "sToNe";
    brush.faces.push_back(face);
    face.texture = "UNLISTED";
    brush.faces.push_back(face);
    entity.brushes.push_back(brush);
    document.entities.push_back(entity);

    const auto bindings = library.bind_map(document);
    assert(bindings.size() == 2);
    assert(bindings[0].found && bindings[0].location.archive_index == 1);
    assert(!bindings[1].found);
    assert(bindings[0].entity_index == 0 && bindings[0].brush_index == 0 &&
           bindings[0].face_index == 0);

    const std::vector<std::uint8_t> invalid = {'N','O','P','E'};
    assert(!library.add_wad("broken.wad", invalid, &error));
    assert(library.archive_count() == 2);

    material::TextureLocation invalid_location{99, 0};
    assert(!library.decode_texture(invalid_location, texture, &error));

    std::cout << "Material tests passed\n";
    return 0;
}
