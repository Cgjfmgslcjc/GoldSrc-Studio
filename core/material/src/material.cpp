#include "goldsrc/material.hpp"

#include <algorithm>
#include <utility>

namespace goldsrc::material {
namespace {
void set_error(Error* error, const std::string& message) {
    if (error) error->message = message;
}
} // namespace

bool Library::add_wad(const std::string& source_name,
                      const std::vector<std::uint8_t>& bytes,
                      Error* error) {
    wad::Archive archive;
    wad::Error wad_error;
    if (!wad::Archive::parse(bytes, archive, &wad_error)) {
        set_error(error, source_name + ": " + wad_error.message);
        return false;
    }
    add_archive(source_name, std::move(archive));
    if (error) error->message.clear();
    return true;
}

bool Library::add_archive(const std::string& source_name, wad::Archive archive) {
    archives_.push_back(MountedArchive{source_name, std::move(archive)});
    return true;
}

const std::string& Library::archive_name(std::size_t index) const {
    return archives_.at(index).source_name;
}

std::vector<std::string> Library::texture_names() const {
    std::vector<std::string> names;
    for (const auto& mounted : archives_) {
        for (const auto& entry : mounted.archive.entries()) {
            if (entry.is_mip_texture() && !entry.name.empty()) names.push_back(entry.name);
        }
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

std::vector<std::string> Library::texture_names(std::size_t archive_index) const {
    if (archive_index >= archives_.size()) return {};
    std::vector<std::string> names;
    for (const auto& entry : archives_[archive_index].archive.entries()) {
        if (entry.is_mip_texture() && !entry.name.empty()) names.push_back(entry.name);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

bool Library::find_texture(const std::string& name, TextureLocation& out) const {
    for (std::size_t i = archives_.size(); i > 0; --i) {
        const std::size_t archive_index = i - 1;
        const wad::Archive& archive = archives_[archive_index].archive;
        const std::size_t entry_index = archive.find_texture(name);
        if (entry_index != archive.entries().size()) {
            out = TextureLocation{archive_index, entry_index};
            return true;
        }
    }
    return false;
}

bool Library::decode_texture(const TextureLocation& location, wad::Texture& out,
                             Error* error) const {
    if (location.archive_index >= archives_.size()) {
        set_error(error, "WAD archive index is out of range");
        return false;
    }
    wad::Error wad_error;
    if (!archives_[location.archive_index].archive.decode_texture(
            location.entry_index, out, &wad_error)) {
        set_error(error, wad_error.message);
        return false;
    }
    if (error) error->message.clear();
    return true;
}

bool Library::resolve_texture(const std::string& name, wad::Texture& out,
                              Error* error) const {
    TextureLocation location;
    if (!find_texture(name, location)) {
        set_error(error, "texture not found in mounted WAD archives: " + name);
        return false;
    }
    return decode_texture(location, out, error);
}

bool Library::resolve_texture(const std::string& name, std::size_t archive_index,
                              wad::Texture& out, Error* error) const {
    if (archive_index >= archives_.size()) {
        set_error(error, "WAD archive index is out of range");
        return false;
    }
    const wad::Archive& archive = archives_[archive_index].archive;
    const std::size_t entry_index = archive.find_texture(name);
    if (entry_index == archive.entries().size()) {
        set_error(error, "texture not found in selected WAD archive: " + name);
        return false;
    }
    return decode_texture(TextureLocation{archive_index, entry_index}, out, error);
}

std::vector<FaceBinding> Library::bind_map(const map::Document& document) const {
    std::vector<FaceBinding> result;
    for (std::size_t entity_index = 0; entity_index < document.entities.size(); ++entity_index) {
        const map::Entity& entity = document.entities[entity_index];
        for (std::size_t brush_index = 0; brush_index < entity.brushes.size(); ++brush_index) {
            const map::Brush& brush = entity.brushes[brush_index];
            for (std::size_t face_index = 0; face_index < brush.faces.size(); ++face_index) {
                const map::Face& face = brush.faces[face_index];
                FaceBinding binding;
                binding.entity_index = entity_index;
                binding.brush_index = brush_index;
                binding.face_index = face_index;
                binding.texture_name = face.texture;
                binding.found = find_texture(face.texture, binding.location);
                result.push_back(std::move(binding));
            }
        }
    }
    return result;
}

} // namespace goldsrc::material
