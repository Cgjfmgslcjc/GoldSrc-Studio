#include "goldsrc/wad.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <utility>

namespace goldsrc::wad {
namespace {

constexpr std::size_t kHeaderSize = 12;
constexpr std::size_t kDirectoryEntrySize = 32;
constexpr std::size_t kMipTextureHeaderSize = 40;
constexpr std::uint32_t kMaximumLumps = 65536;
constexpr std::uint32_t kMaximumTextureDimension = 8192;

std::uint16_t read_u16(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1]) << 8u);
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8u) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16u) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24u);
}

bool range_valid(std::size_t total, std::uint64_t offset, std::uint64_t length) {
    return offset <= total && length <= static_cast<std::uint64_t>(total) - offset;
}

std::string read_name(const std::vector<std::uint8_t>& bytes,
                      std::size_t offset, std::size_t length) {
    std::size_t end = 0;
    while (end < length && bytes[offset + end] != 0) ++end;
    return std::string(reinterpret_cast<const char*>(bytes.data() + offset), end);
}

std::string lower_ascii(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

void set_error(Error* error, const std::string& message) {
    if (error) error->message = message;
}

} // namespace

bool Archive::parse(const std::vector<std::uint8_t>& bytes,
                    Archive& out, Error* error) {
    if (bytes.size() < kHeaderSize) {
        set_error(error, "WAD file is shorter than its header");
        return false;
    }
    if (bytes[0] != 'W' || bytes[1] != 'A' || bytes[2] != 'D' || bytes[3] != '3') {
        set_error(error, "unsupported WAD signature (expected WAD3)");
        return false;
    }

    const std::uint32_t count = read_u32(bytes, 4);
    const std::uint32_t directory_offset = read_u32(bytes, 8);
    if (count > kMaximumLumps) {
        set_error(error, "WAD lump count exceeds the safety limit");
        return false;
    }
    const std::uint64_t directory_size =
        static_cast<std::uint64_t>(count) * kDirectoryEntrySize;
    if (!range_valid(bytes.size(), directory_offset, directory_size) ||
        directory_offset < kHeaderSize) {
        set_error(error, "WAD directory is outside the file bounds");
        return false;
    }

    Archive parsed;
    parsed.bytes_ = bytes;
    parsed.entries_.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t at = static_cast<std::size_t>(directory_offset) +
                               static_cast<std::size_t>(i) * kDirectoryEntrySize;
        Entry entry;
        entry.file_offset = read_u32(bytes, at);
        entry.disk_size = read_u32(bytes, at + 4);
        entry.uncompressed_size = read_u32(bytes, at + 8);
        entry.type = bytes[at + 12];
        entry.compression = bytes[at + 13];
        entry.name = read_name(bytes, at + 16, 16);

        if (!range_valid(bytes.size(), entry.file_offset, entry.disk_size)) {
            set_error(error, "WAD lump data is outside the file bounds");
            return false;
        }
        if (entry.compression == 0 && entry.disk_size < entry.uncompressed_size) {
            set_error(error, "uncompressed WAD lump is smaller than its declared size");
            return false;
        }
        parsed.entries_.push_back(std::move(entry));
    }

    out = std::move(parsed);
    if (error) error->message.clear();
    return true;
}

bool Archive::decode_texture(std::size_t entry_index, Texture& out,
                             Error* error) const {
    if (entry_index >= entries_.size()) {
        set_error(error, "WAD texture entry index is out of range");
        return false;
    }
    const Entry& entry = entries_[entry_index];
    if (!entry.is_mip_texture()) {
        set_error(error, "selected WAD entry is not a mip texture");
        return false;
    }
    if (entry.compression != 0) {
        set_error(error, "compressed WAD mip textures are not supported");
        return false;
    }
    if (entry.uncompressed_size < kMipTextureHeaderSize ||
        entry.disk_size < kMipTextureHeaderSize) {
        set_error(error, "WAD mip texture header is truncated");
        return false;
    }

    const std::size_t base = entry.file_offset;
    const std::uint32_t width = read_u32(bytes_, base + 16);
    const std::uint32_t height = read_u32(bytes_, base + 20);
    if (width == 0 || height == 0 || width > kMaximumTextureDimension ||
        height > kMaximumTextureDimension) {
        set_error(error, "WAD mip texture has invalid dimensions");
        return false;
    }
    const std::uint64_t pixel_count = static_cast<std::uint64_t>(width) * height;
    if (pixel_count > std::numeric_limits<std::size_t>::max()) {
        set_error(error, "WAD texture dimensions overflow addressable memory");
        return false;
    }

    std::uint32_t mip_offsets[4]{};
    for (std::size_t i = 0; i < 4; ++i) {
        mip_offsets[i] = read_u32(bytes_, base + 24 + i * 4);
    }
    if (mip_offsets[0] < kMipTextureHeaderSize) {
        set_error(error, "WAD mip texture has no embedded base mip level");
        return false;
    }

    std::uint64_t mip_sizes[4]{};
    std::uint32_t mip_width = width;
    std::uint32_t mip_height = height;
    for (std::size_t i = 0; i < 4; ++i) {
        mip_sizes[i] = static_cast<std::uint64_t>(mip_width) * mip_height;
        if (mip_offsets[i] < kMipTextureHeaderSize ||
            !range_valid(entry.uncompressed_size, mip_offsets[i], mip_sizes[i])) {
            set_error(error, "WAD mip level is outside the declared texture data");
            return false;
        }
        if (i > 0) {
            const std::uint64_t previous_end =
                static_cast<std::uint64_t>(mip_offsets[i - 1]) + mip_sizes[i - 1];
            if (mip_offsets[i] < previous_end) {
                set_error(error, "WAD mip levels overlap or are out of order");
                return false;
            }
        }
        mip_width = std::max<std::uint32_t>(1, mip_width / 2);
        mip_height = std::max<std::uint32_t>(1, mip_height / 2);
    }

    const std::uint64_t palette_offset =
        static_cast<std::uint64_t>(mip_offsets[3]) + mip_sizes[3];
    if (!range_valid(entry.uncompressed_size, palette_offset, 2)) {
        set_error(error, "WAD texture palette header is missing");
        return false;
    }
    const std::uint16_t palette_count =
        read_u16(bytes_, base + static_cast<std::size_t>(palette_offset));
    if (palette_count == 0 || palette_count > 256 ||
        !range_valid(entry.uncompressed_size, palette_offset + 2,
                     static_cast<std::uint64_t>(palette_count) * 3)) {
        set_error(error, "WAD texture palette is invalid or truncated");
        return false;
    }

    Texture decoded;
    decoded.name = entry.name.empty() ? read_name(bytes_, base, 16) : entry.name;
    decoded.width = width;
    decoded.height = height;
    const std::size_t pixel_start = base + mip_offsets[0];
    decoded.indexed_pixels.assign(bytes_.begin() + static_cast<std::ptrdiff_t>(pixel_start),
                                  bytes_.begin() + static_cast<std::ptrdiff_t>(pixel_start + pixel_count));
    const std::size_t palette_start = base + static_cast<std::size_t>(palette_offset) + 2;
    const std::size_t palette_bytes = static_cast<std::size_t>(palette_count) * 3;
    decoded.palette_rgb.assign(bytes_.begin() + static_cast<std::ptrdiff_t>(palette_start),
                               bytes_.begin() + static_cast<std::ptrdiff_t>(palette_start + palette_bytes));

    for (std::uint8_t index : decoded.indexed_pixels) {
        if (index >= palette_count) {
            set_error(error, "WAD texture pixel references a missing palette entry");
            return false;
        }
    }

    out = std::move(decoded);
    if (error) error->message.clear();
    return true;
}

std::size_t Archive::find_texture(const std::string& name) const noexcept {
    const std::string wanted = lower_ascii(name);
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].is_mip_texture() && lower_ascii(entries_[i].name) == wanted) return i;
    }
    return entries_.size();
}

} // namespace goldsrc::wad
