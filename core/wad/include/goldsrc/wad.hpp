#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace goldsrc::wad {

constexpr std::uint8_t kMipTextureType = 0x43;

struct Entry {
    std::string name;
    std::uint32_t file_offset = 0;
    std::uint32_t disk_size = 0;
    std::uint32_t uncompressed_size = 0;
    std::uint8_t type = 0;
    std::uint8_t compression = 0;

    bool is_mip_texture() const noexcept {
        return type == kMipTextureType;
    }
};

struct Texture {
    std::string name;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> indexed_pixels;
    // RGB triplets; palette index i occupies bytes [i*3, i*3+3).
    std::vector<std::uint8_t> palette_rgb;
};

struct Error {
    std::string message;
};

class Archive {
public:
    static bool parse(const std::vector<std::uint8_t>& bytes,
                      Archive& out, Error* error = nullptr);

    const std::vector<Entry>& entries() const noexcept { return entries_; }

    bool decode_texture(std::size_t entry_index, Texture& out,
                        Error* error = nullptr) const;

    std::size_t find_texture(const std::string& name) const noexcept;

private:
    std::vector<std::uint8_t> bytes_;
    std::vector<Entry> entries_;
};

} // namespace goldsrc::wad
