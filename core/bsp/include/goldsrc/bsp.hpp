#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace goldsrc::bsp {

constexpr std::int32_t kBspVersion30 = 30;
constexpr std::size_t kLumpCount = 15;

enum class LumpIndex : std::size_t {
    Entities = 0,
    Planes = 1,
    Textures = 2,
    Vertices = 3,
    Visibility = 4,
    Nodes = 5,
    TexInfo = 6,
    Faces = 7,
    Lighting = 8,
    ClipNodes = 9,
    Leaves = 10,
    MarkSurfaces = 11,
    Edges = 12,
    SurfEdges = 13,
    Models = 14
};

struct Lump {
    std::uint32_t file_offset = 0;
    std::uint32_t file_length = 0;
    std::vector<std::uint8_t> data;
};

struct Error {
    std::string message;
};

class Document {
public:
    static bool parse(const std::vector<std::uint8_t>& bytes,
                      Document& out,
                      Error* error = nullptr);

    bool serialize(std::vector<std::uint8_t>& out,
                   Error* error = nullptr) const;

    const Lump& lump(LumpIndex index) const;
    Lump& lump(LumpIndex index);

    std::int32_t version() const noexcept { return version_; }
    bool set_entities(const std::string& entity_text, Error* error = nullptr);
    std::string entities_text() const;

private:
    std::int32_t version_ = kBspVersion30;
    std::array<Lump, kLumpCount> lumps_{};
};

} // namespace goldsrc::bsp
