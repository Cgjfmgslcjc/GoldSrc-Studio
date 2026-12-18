#include "goldsrc/wad.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace goldsrc::wad;

static void put_u16(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint16_t value) {
    bytes[at] = static_cast<std::uint8_t>(value & 0xffu);
    bytes[at + 1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
}

static void put_u32(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint32_t value) {
    bytes[at] = static_cast<std::uint8_t>(value & 0xffu);
    bytes[at + 1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
    bytes[at + 2] = static_cast<std::uint8_t>((value >> 16u) & 0xffu);
    bytes[at + 3] = static_cast<std::uint8_t>((value >> 24u) & 0xffu);
}

static std::vector<std::uint8_t> make_fixture() {
    constexpr std::uint32_t lump_offset = 12;
    constexpr std::uint32_t lump_size = 40 + 256 + 64 + 16 + 4 + 2 + 768;
    constexpr std::uint32_t directory_offset = lump_offset + lump_size;
    std::vector<std::uint8_t> bytes(directory_offset + 32, 0);
    bytes[0] = 'W'; bytes[1] = 'A'; bytes[2] = 'D'; bytes[3] = '3';
    put_u32(bytes, 4, 1);
    put_u32(bytes, 8, directory_offset);

    const std::size_t mip = lump_offset;
    const char name[] = "TEST_TEXTURE";
    for (std::size_t i = 0; i < sizeof(name) - 1; ++i) bytes[mip + i] = static_cast<std::uint8_t>(name[i]);
    put_u32(bytes, mip + 16, 16);
    put_u32(bytes, mip + 20, 16);
    put_u32(bytes, mip + 24, 40);
    put_u32(bytes, mip + 28, 296);
    put_u32(bytes, mip + 32, 360);
    put_u32(bytes, mip + 36, 376);

    for (std::size_t i = 0; i < 256; ++i) bytes[mip + 40 + i] = static_cast<std::uint8_t>(i);
    // The other mip levels are filled with palette index 1.
    for (std::size_t i = 296; i < 380; ++i) bytes[mip + i] = 1;
    put_u16(bytes, mip + 380, 256);
    for (std::size_t i = 0; i < 768; ++i) bytes[mip + 382 + i] = static_cast<std::uint8_t>(i % 256);

    put_u32(bytes, directory_offset, lump_offset);
    put_u32(bytes, directory_offset + 4, lump_size);
    put_u32(bytes, directory_offset + 8, lump_size);
    bytes[directory_offset + 12] = kMipTextureType;
    bytes[directory_offset + 13] = 0;
    for (std::size_t i = 0; i < sizeof(name) - 1; ++i)
        bytes[directory_offset + 16 + i] = static_cast<std::uint8_t>(name[i]);
    return bytes;
}

int main() {
    Error error;
    Archive archive;
    const auto fixture = make_fixture();
    assert(Archive::parse(fixture, archive, &error));
    assert(archive.entries().size() == 1);
    assert(archive.entries()[0].is_mip_texture());
    assert(archive.find_texture("test_texture") == 0);

    Texture texture;
    assert(archive.decode_texture(0, texture, &error));
    assert(texture.name == "TEST_TEXTURE");
    assert(texture.width == 16 && texture.height == 16);
    assert(texture.indexed_pixels.size() == 256);
    assert(texture.indexed_pixels[255] == 255);
    assert(texture.palette_rgb.size() == 768);

    auto truncated = fixture;
    truncated[8] = 0xff;
    truncated[9] = 0xff;
    truncated[10] = 0xff;
    truncated[11] = 0x7f;
    Archive invalid;
    assert(!Archive::parse(truncated, invalid, &error));

    auto bad_palette = fixture;
    put_u16(bad_palette, 12 + 380, 0);
    Archive bad_archive;
    assert(Archive::parse(bad_palette, bad_archive, &error));
    assert(!bad_archive.decode_texture(0, texture, &error));

    std::cout << "WAD tests passed\n";
    return 0;
}
