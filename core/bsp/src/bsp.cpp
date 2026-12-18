#include "goldsrc/bsp.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace goldsrc::bsp {
namespace {

constexpr std::size_t kHeaderSize = 4 + kLumpCount * 8;
constexpr std::size_t kMaxFileSize = 512u * 1024u * 1024u;

std::uint32_t read_u32_le(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0])
        | (static_cast<std::uint32_t>(p[1]) << 8u)
        | (static_cast<std::uint32_t>(p[2]) << 16u)
        | (static_cast<std::uint32_t>(p[3]) << 24u);
}

void write_u32_le(std::uint8_t* p, std::uint32_t value) {
    p[0] = static_cast<std::uint8_t>(value & 0xffu);
    p[1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
    p[2] = static_cast<std::uint8_t>((value >> 16u) & 0xffu);
    p[3] = static_cast<std::uint8_t>((value >> 24u) & 0xffu);
}

bool fail(Error* error, const char* message) {
    if (error) error->message = message;
    return false;
}

std::size_t align4(std::size_t value) {
    return (value + 3u) & ~std::size_t(3u);
}

} // namespace

bool Document::parse(const std::vector<std::uint8_t>& bytes,
                     Document& out,
                     Error* error) {
    if (bytes.size() < kHeaderSize)
        return fail(error, "File is smaller than a BSP30 header.");
    if (bytes.size() > kMaxFileSize)
        return fail(error, "BSP file exceeds the configured 512 MiB safety limit.");

    const auto version = static_cast<std::int32_t>(read_u32_le(bytes.data()));
    if (version != kBspVersion30)
        return fail(error, "Unsupported BSP version; this parser currently accepts GoldSrc BSP30 only.");

    Document parsed;
    parsed.version_ = version;

    struct Range { std::uint64_t begin; std::uint64_t end; };
    std::array<Range, kLumpCount> ranges{};

    for (std::size_t i = 0; i < kLumpCount; ++i) {
        const std::size_t header_offset = 4 + i * 8;
        const std::uint32_t offset = read_u32_le(bytes.data() + header_offset);
        const std::uint32_t length = read_u32_le(bytes.data() + header_offset + 4);
        const std::uint64_t end = static_cast<std::uint64_t>(offset) + length;

        if (length != 0 && offset < kHeaderSize)
            return fail(error, "A non-empty lump overlaps the BSP header.");
        if (end > bytes.size())
            return fail(error, "A lump extends beyond the end of the BSP file.");

        ranges[i] = {offset, end};
        Lump& lump = parsed.lumps_[i];
        lump.file_offset = offset;
        lump.file_length = length;
        if (length != 0) {
            lump.data.assign(bytes.begin() + offset, bytes.begin() + static_cast<std::size_t>(end));
        }
    }

    // Overlapping ranges are rejected unless they are exact aliases. Exact aliases
    // are retained as independent byte vectors and will be laid out safely on save.
    for (std::size_t i = 0; i < kLumpCount; ++i) {
        if (ranges[i].begin == ranges[i].end) continue;
        for (std::size_t j = i + 1; j < kLumpCount; ++j) {
            if (ranges[j].begin == ranges[j].end) continue;
            const bool overlaps = ranges[i].begin < ranges[j].end
                               && ranges[j].begin < ranges[i].end;
            const bool exact_alias = ranges[i].begin == ranges[j].begin
                                  && ranges[i].end == ranges[j].end;
            if (overlaps && !exact_alias)
                return fail(error, "BSP lump ranges overlap inconsistently.");
        }
    }

    out = std::move(parsed);
    if (error) error->message.clear();
    return true;
}

bool Document::serialize(std::vector<std::uint8_t>& out, Error* error) const {
    std::uint64_t total = kHeaderSize;
    for (const Lump& lump : lumps_) {
        total = align4(static_cast<std::size_t>(total));
        total += lump.data.size();
        if (total > std::numeric_limits<std::uint32_t>::max()
            || total > kMaxFileSize)
            return fail(error, "Serialized BSP exceeds supported size limits.");
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(total), 0);
    write_u32_le(bytes.data(), static_cast<std::uint32_t>(version_));

    std::size_t cursor = kHeaderSize;
    for (std::size_t i = 0; i < kLumpCount; ++i) {
        cursor = align4(cursor);
        const Lump& lump = lumps_[i];
        if (cursor > std::numeric_limits<std::uint32_t>::max()
            || lump.data.size() > std::numeric_limits<std::uint32_t>::max())
            return fail(error, "A lump cannot be represented by BSP30 offsets.");

        const std::size_t header_offset = 4 + i * 8;
        write_u32_le(bytes.data() + header_offset, static_cast<std::uint32_t>(cursor));
        write_u32_le(bytes.data() + header_offset + 4,
                     static_cast<std::uint32_t>(lump.data.size()));

        std::copy(lump.data.begin(), lump.data.end(), bytes.begin() + cursor);
        cursor += lump.data.size();
    }

    out.swap(bytes);
    if (error) error->message.clear();
    return true;
}

const Lump& Document::lump(LumpIndex index) const {
    return lumps_[static_cast<std::size_t>(index)];
}

Lump& Document::lump(LumpIndex index) {
    return lumps_[static_cast<std::size_t>(index)];
}

bool Document::set_entities(const std::string& entity_text, Error* error) {
    if (entity_text.find('\0') != std::string::npos)
        return fail(error, "Entity text must not contain embedded NUL bytes.");

    Lump& entities = lumps_[static_cast<std::size_t>(LumpIndex::Entities)];
    entities.data.assign(entity_text.begin(), entity_text.end());
    if (entities.data.empty() || entities.data.back() != 0)
        entities.data.push_back(0);

    if (error) error->message.clear();
    return true;
}

std::string Document::entities_text() const {
    const auto& data = lumps_[static_cast<std::size_t>(LumpIndex::Entities)].data;
    auto end = std::find(data.begin(), data.end(), static_cast<std::uint8_t>(0));
    return std::string(data.begin(), end);
}

} // namespace goldsrc::bsp
