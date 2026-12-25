#pragma once

#include "goldsrc/map.hpp"
#include "goldsrc/wad.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace goldsrc::material {

struct Error {
    std::string message;
};

struct TextureLocation {
    std::size_t archive_index = 0;
    std::size_t entry_index = 0;
};

struct FaceBinding {
    std::size_t entity_index = 0;
    std::size_t brush_index = 0;
    std::size_t face_index = 0;
    std::string texture_name;
    bool found = false;
    TextureLocation location;
};

class Library {
public:
    // Archives are searched newest-first: a later WAD overrides earlier WADs.
    bool add_wad(const std::string& source_name,
                 const std::vector<std::uint8_t>& bytes,
                 Error* error = nullptr);
    bool add_archive(const std::string& source_name, wad::Archive archive);

    std::size_t archive_count() const noexcept { return archives_.size(); }
    std::vector<std::string> texture_names() const;
    std::vector<std::string> texture_names(std::size_t archive_index) const;
    const std::string& archive_name(std::size_t index) const;

    bool find_texture(const std::string& name, TextureLocation& out) const;
    bool decode_texture(const TextureLocation& location, wad::Texture& out,
                        Error* error = nullptr) const;
    bool resolve_texture(const std::string& name, wad::Texture& out,
                         Error* error = nullptr) const;
    bool resolve_texture(const std::string& name, std::size_t archive_index,
                         wad::Texture& out, Error* error = nullptr) const;

    std::vector<FaceBinding> bind_map(const map::Document& document) const;

private:
    struct MountedArchive {
        std::string source_name;
        wad::Archive archive;
    };
    std::vector<MountedArchive> archives_;
};

} // namespace goldsrc::material
