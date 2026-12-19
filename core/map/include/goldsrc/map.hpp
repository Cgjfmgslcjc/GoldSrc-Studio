#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace goldsrc::map {

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;
};

enum class TextureMapping {
    Legacy,
    Valve220
};

struct Face {
    Vec3 points[3]{};
    std::string texture;
    TextureMapping mapping = TextureMapping::Legacy;

    // Legacy projection: shift U, shift V, rotation, scale U, scale V.
    float shift_u = 0;
    float shift_v = 0;
    float rotation = 0;
    float scale_u = 1;
    float scale_v = 1;

    // Valve 220 projection: XYZ axis and shift for U and V.
    float u_axis[4]{1, 0, 0, 0};
    float v_axis[4]{0, 1, 0, 0};
};

struct Brush {
    std::vector<Face> faces;
};

struct Property {
    std::string key;
    std::string value;
};

struct Entity {
    std::vector<Property> properties;
    std::vector<Brush> brushes;

    const std::string* find_property(const std::string& key) const noexcept;
    void set_property(std::string key, std::string value);
};

struct Document {
    std::vector<Entity> entities;

    static bool parse(const std::string& text, Document& out,
                      std::string* error = nullptr);
    bool serialize(std::string& out, std::string* error = nullptr) const;
};

enum class ValidationSeverity {
    Warning,
    Error
};

struct ValidationIssue {
    ValidationSeverity severity = ValidationSeverity::Warning;
    std::size_t entity_index = static_cast<std::size_t>(-1);
    std::size_t brush_index = static_cast<std::size_t>(-1);
    std::size_t face_index = static_cast<std::size_t>(-1);
    std::string message;
};

// Performs non-destructive structural and common GoldSrc MAP checks.
std::vector<ValidationIssue> validate(const Document& document);

} // namespace goldsrc::map
