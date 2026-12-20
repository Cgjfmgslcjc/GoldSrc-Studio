#include "goldsrc/map.hpp"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <set>
#include <unordered_map>
#include <utility>

namespace goldsrc::map {
namespace {

enum class TokenKind { Word, String, OpenBrace, CloseBrace, OpenParen, CloseParen, OpenBracket, CloseBracket, End };

struct Token {
    TokenKind kind = TokenKind::End;
    std::string value;
    std::size_t line = 1;
    std::size_t column = 1;
};

class Lexer {
public:
    explicit Lexer(const std::string& input) : input_(input) {}

    bool next(Token& token, std::string& error) {
        if (!skip_space_and_comments(error)) return false;
        token = {};
        token.line = line_;
        token.column = column_;
        if (position_ >= input_.size()) {
            token.kind = TokenKind::End;
            return true;
        }

        const char c = input_[position_];
        switch (c) {
            case '{':
                if (position_ + 1 < input_.size() &&
                    input_[position_ + 1] != ' ' && input_[position_ + 1] != '\t' &&
                    input_[position_ + 1] != '\r' && input_[position_ + 1] != '\n') {
                    token.kind = TokenKind::Word;
                    token.value.push_back('{');
                    advance();
                    while (position_ < input_.size()) {
                        const char next = input_[position_];
                        if (next == ' ' || next == '\t' || next == '\r' || next == '\n' ||
                            next == '{' || next == '}' || next == '(' || next == ')' ||
                            next == '[' || next == ']' || next == '"') break;
                        token.value.push_back(next);
                        advance();
                    }
                    return true;
                }
                token.kind = TokenKind::OpenBrace; advance(); return true;
            case '}': token.kind = TokenKind::CloseBrace; advance(); return true;
            case '(': token.kind = TokenKind::OpenParen; advance(); return true;
            case ')': token.kind = TokenKind::CloseParen; advance(); return true;
            case '[': token.kind = TokenKind::OpenBracket; advance(); return true;
            case ']': token.kind = TokenKind::CloseBracket; advance(); return true;
            case '"': return read_quoted(token, error);
            default: return read_word(token, error);
        }
    }

private:
    void advance() {
        if (input_[position_++] == '\n') {
            ++line_;
            column_ = 1;
        } else {
            ++column_;
        }
    }

    bool skip_space_and_comments(std::string& error) {
        for (;;) {
            while (position_ < input_.size() &&
                   (input_[position_] == ' ' || input_[position_] == '\t' ||
                    input_[position_] == '\r' || input_[position_] == '\n')) {
                advance();
            }
            if (position_ + 1 >= input_.size() || input_[position_] != '/') return true;
            if (input_[position_ + 1] == '/') {
                while (position_ < input_.size() && input_[position_] != '\n') advance();
                continue;
            }
            if (input_[position_ + 1] == '*') {
                advance();
                advance();
                while (position_ + 1 < input_.size() &&
                       !(input_[position_] == '*' && input_[position_ + 1] == '/')) {
                    advance();
                }
                if (position_ + 1 >= input_.size()) {
                    error = "unterminated block comment at line " + std::to_string(line_) +
                            ", column " + std::to_string(column_);
                    return false;
                }
                advance();
                advance();
                continue;
            }
            return true;
        }
    }

    bool read_quoted(Token& token, std::string& error) {
        token.kind = TokenKind::String;
        advance();
        while (position_ < input_.size()) {
            char c = input_[position_];
            advance();
            if (c == '"') return true;
            if (c == '\\') {
                if (position_ >= input_.size()) break;
                c = input_[position_];
                advance();
                switch (c) {
                    case 'n': token.value.push_back('\n'); break;
                    case 'r': token.value.push_back('\r'); break;
                    case 't': token.value.push_back('\t'); break;
                    default: token.value.push_back(c); break;
                }
            } else {
                token.value.push_back(c);
            }
        }
        error = "unterminated quoted string at " + location(token);
        return false;
    }

    bool read_word(Token& token, std::string& error) {
        token.kind = TokenKind::Word;
        while (position_ < input_.size()) {
            const char c = input_[position_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
                c == '{' || c == '}' || c == '(' || c == ')' ||
                c == '[' || c == ']' || c == '"') break;
            if (c == '/' && position_ + 1 < input_.size() &&
                (input_[position_ + 1] == '/' || input_[position_ + 1] == '*')) break;
            token.value.push_back(c);
            advance();
        }
        if (token.value.empty()) {
            error = "unexpected character at " + location(token);
            return false;
        }
        return true;
    }

    static std::string location(const Token& t) {
        return "line " + std::to_string(t.line) + ", column " + std::to_string(t.column);
    }

    const std::string& input_;
    std::size_t position_ = 0;
    std::size_t line_ = 1;
    std::size_t column_ = 1;
};

class Parser {
public:
    explicit Parser(const std::string& input) : lexer_(input) {}

    bool run(Document& out, std::string* error) {
        Document parsed;
        if (!advance()) return fail(error);
        while (current_.kind != TokenKind::End) {
            if (current_.kind != TokenKind::OpenBrace) {
                set_error("expected entity opening brace");
                return fail(error);
            }
            Entity entity;
            if (!parse_entity(entity)) return fail(error);
            parsed.entities.push_back(std::move(entity));
        }
        out = std::move(parsed);
        if (error) error->clear();
        return true;
    }

private:
    bool advance() {
        if (!lexer_.next(current_, error_)) return false;
        return true;
    }

    bool expect(TokenKind kind, const char* message) {
        if (current_.kind != kind) {
            set_error(message);
            return false;
        }
        return true;
    }

    void set_error(const std::string& message) {
        if (error_.empty()) {
            error_ = message + " at line " + std::to_string(current_.line) +
                     ", column " + std::to_string(current_.column);
        }
    }

    bool fail(std::string* error) {
        if (error) *error = error_;
        return false;
    }

    bool parse_float(float& value) {
        if (current_.kind != TokenKind::Word) {
            set_error("expected numeric value");
            return false;
        }
        errno = 0;
        char* end = nullptr;
        const float parsed = std::strtof(current_.value.c_str(), &end);
        if (errno == ERANGE || end == current_.value.c_str() || *end != '\0' ||
            !std::isfinite(parsed)) {
            set_error("invalid or non-finite number '" + current_.value + "'");
            return false;
        }
        value = parsed;
        return advance();
    }

    bool parse_vec3(Vec3& v) {
        if (!expect(TokenKind::OpenParen, "expected '(' before plane point") || !advance()) return false;
        if (!parse_float(v.x) || !parse_float(v.y) || !parse_float(v.z)) return false;
        if (!expect(TokenKind::CloseParen, "expected ')' after plane point") || !advance()) return false;
        return true;
    }

    bool parse_axis(float axis[4]) {
        if (!expect(TokenKind::OpenBracket, "expected '[' before texture axis") || !advance()) return false;
        for (int i = 0; i < 4; ++i) if (!parse_float(axis[i])) return false;
        if (!expect(TokenKind::CloseBracket, "expected ']' after texture axis") || !advance()) return false;
        return true;
    }

    bool parse_face(Face& face) {
        if (!parse_vec3(face.points[0]) || !parse_vec3(face.points[1]) ||
            !parse_vec3(face.points[2])) return false;
        if (current_.kind != TokenKind::Word && current_.kind != TokenKind::String) {
            set_error("expected texture name");
            return false;
        }
        face.texture = current_.value;
        if (!advance()) return false;

        if (current_.kind == TokenKind::OpenBracket) {
            face.mapping = TextureMapping::Valve220;
            if (!parse_axis(face.u_axis) || !parse_axis(face.v_axis) ||
                !parse_float(face.rotation) || !parse_float(face.scale_u) ||
                !parse_float(face.scale_v)) return false;
        } else {
            face.mapping = TextureMapping::Legacy;
            if (!parse_float(face.shift_u) || !parse_float(face.shift_v) ||
                !parse_float(face.rotation) || !parse_float(face.scale_u) ||
                !parse_float(face.scale_v)) return false;
        }
        if (face.scale_u == 0 || face.scale_v == 0) {
            set_error("texture scale must not be zero");
            return false;
        }
        return true;
    }

    bool parse_brush(Brush& brush) {
        if (!advance()) return false; // consume opening brace
        while (current_.kind != TokenKind::CloseBrace) {
            if (current_.kind == TokenKind::End) {
                set_error("unexpected end of file inside brush");
                return false;
            }
            Face face;
            if (!parse_face(face)) return false;
            brush.faces.push_back(std::move(face));
        }
        if (brush.faces.empty()) {
            set_error("brush must contain at least one face");
            return false;
        }
        return advance();
    }

    bool parse_entity(Entity& entity) {
        if (!advance()) return false; // consume opening brace
        while (current_.kind != TokenKind::CloseBrace) {
            if (current_.kind == TokenKind::End) {
                set_error("unexpected end of file inside entity");
                return false;
            }
            if (current_.kind == TokenKind::OpenBrace) {
                Brush brush;
                if (!parse_brush(brush)) return false;
                entity.brushes.push_back(std::move(brush));
                continue;
            }
            if (current_.kind != TokenKind::String) {
                set_error("expected quoted entity property key or brush");
                return false;
            }
            Property property;
            property.key = current_.value;
            if (!advance() || current_.kind != TokenKind::String) {
                set_error("expected quoted entity property value");
                return false;
            }
            property.value = current_.value;
            if (!advance()) return false;
            entity.properties.push_back(std::move(property));
        }
        return advance();
    }

    Lexer lexer_;
    Token current_;
    std::string error_;
};

void write_quoted(std::ostringstream& out, const std::string& value) {
    out << '"';
    for (char c : value) {
        switch (c) {
            case '\\': out << "\\\\"; break;
            case '"': out << "\\\""; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default: out << c; break;
        }
    }
    out << '"';
}

bool safe_texture_name(const std::string& name) {
    if (name.empty()) return false;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (c <= 0x20 || c == '"' || (c == '{' && i != 0) || c == '}' || c == '(' ||
            c == ')' || c == '[' || c == ']') return false;
    }
    return true;
}

bool finite_face(const Face& face) {
    for (const auto& p : face.points) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    }
    if (!std::isfinite(face.rotation) || !std::isfinite(face.scale_u) ||
        !std::isfinite(face.scale_v) || face.scale_u == 0 || face.scale_v == 0) return false;
    if (face.mapping == TextureMapping::Legacy) {
        return std::isfinite(face.shift_u) && std::isfinite(face.shift_v);
    }
    for (float v : face.u_axis) if (!std::isfinite(v)) return false;
    for (float v : face.v_axis) if (!std::isfinite(v)) return false;
    return true;
}

} // namespace

const std::string* Entity::find_property(const std::string& key) const noexcept {
    for (const auto& property : properties) {
        if (property.key == key) return &property.value;
    }
    return nullptr;
}

void Entity::set_property(std::string key, std::string value) {
    for (auto& property : properties) {
        if (property.key == key) {
            property.value = std::move(value);
            return;
        }
    }
    properties.push_back({std::move(key), std::move(value)});
}

bool Document::parse(const std::string& text, Document& out, std::string* error) {
    return Parser(text).run(out, error);
}

bool Document::serialize(std::string& out, std::string* error) const {
    std::ostringstream stream;
    stream << std::setprecision(9);
    for (const auto& entity : entities) {
        stream << "{\n";
        for (const auto& property : entity.properties) {
            stream << "  ";
            write_quoted(stream, property.key);
            stream << ' ';
            write_quoted(stream, property.value);
            stream << "\n";
        }
        for (const auto& brush : entity.brushes) {
            if (brush.faces.empty()) {
                if (error) *error = "cannot serialize an empty brush";
                return false;
            }
            stream << "  {\n";
            for (const auto& face : brush.faces) {
                if (!finite_face(face) || !safe_texture_name(face.texture)) {
                    if (error) *error = "face contains invalid numeric data or a texture name that cannot be written in MAP syntax";
                    return false;
                }
                stream << "    ( " << face.points[0].x << ' ' << face.points[0].y << ' ' << face.points[0].z
                       << " ) ( " << face.points[1].x << ' ' << face.points[1].y << ' ' << face.points[1].z
                       << " ) ( " << face.points[2].x << ' ' << face.points[2].y << ' ' << face.points[2].z
                       << " ) ";
                // GoldSrc MAP compilers expect the texture identifier as a bare token.
                stream << face.texture;
                if (face.mapping == TextureMapping::Valve220) {
                    stream << " [ " << face.u_axis[0] << ' ' << face.u_axis[1] << ' ' << face.u_axis[2] << ' ' << face.u_axis[3]
                           << " ] [ " << face.v_axis[0] << ' ' << face.v_axis[1] << ' ' << face.v_axis[2] << ' ' << face.v_axis[3]
                           << " ] ";
                } else {
                    stream << ' ' << face.shift_u << ' ' << face.shift_v;
                }
                stream << ' ' << face.rotation << ' ' << face.scale_u << ' ' << face.scale_v << "\n";
            }
            stream << "  }\n";
        }
        stream << "}\n";
    }
    out = stream.str();
    if (error) error->clear();
    return true;
}


std::vector<ValidationIssue> validate(const Document& document) {
    constexpr std::size_t no_index = static_cast<std::size_t>(-1);
    std::vector<ValidationIssue> issues;
    const auto add = [&](ValidationSeverity severity, std::size_t entity,
                         std::size_t brush, std::size_t face, std::string message) {
        issues.push_back({severity, entity, brush, face, std::move(message)});
    };

    if (document.entities.empty()) {
        add(ValidationSeverity::Error, no_index, no_index, no_index,
            "document contains no entities");
        return issues;
    }

    std::size_t worldspawn_count = 0;
    std::unordered_map<std::string, std::size_t> targetnames;
    for (std::size_t ei = 0; ei < document.entities.size(); ++ei) {
        const auto& entity = document.entities[ei];
        const auto* classname = entity.find_property("classname");
        if (!classname) {
            add(ValidationSeverity::Error, ei, no_index, no_index,
                "entity has no classname property");
        } else if (classname->empty()) {
            add(ValidationSeverity::Error, ei, no_index, no_index,
                "classname is empty");
        }

        const std::string class_name = classname ? *classname : std::string{};
        if (class_name == "worldspawn") {
            ++worldspawn_count;
            if (ei != 0) {
                add(ValidationSeverity::Warning, ei, no_index, no_index,
                    "worldspawn should be the first entity");
            }
            if (entity.brushes.empty()) {
                add(ValidationSeverity::Warning, ei, no_index, no_index,
                    "worldspawn has no brushes");
            }
        }

        std::set<std::string> property_keys;
        for (const auto& property : entity.properties) {
            if (property.key.empty()) {
                add(ValidationSeverity::Error, ei, no_index, no_index,
                    "entity contains an empty property key");
            } else if (!property_keys.insert(property.key).second) {
                add(ValidationSeverity::Warning, ei, no_index, no_index,
                    "duplicate entity property key: " + property.key);
            }
        }

        const auto* targetname = entity.find_property("targetname");
        if (targetname && !targetname->empty()) {
            const auto inserted = targetnames.emplace(*targetname, ei);
            if (!inserted.second) {
                add(ValidationSeverity::Warning, ei, no_index, no_index,
                    "duplicate targetname: " + *targetname);
            }
        }

        const auto* origin = entity.find_property("origin");
        if (entity.brushes.empty() && class_name != "worldspawn" && !origin) {
            add(ValidationSeverity::Warning, ei, no_index, no_index,
                "point entity has no origin");
        } else if (origin) {
            std::istringstream stream(*origin);
            double x = 0, y = 0, z = 0;
            std::string extra;
            if (!(stream >> x >> y >> z) || (stream >> extra) ||
                !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                add(ValidationSeverity::Error, ei, no_index, no_index,
                    "origin must contain exactly three finite coordinates");
            }
        }

        for (std::size_t bi = 0; bi < entity.brushes.size(); ++bi) {
            const auto& brush = entity.brushes[bi];
            if (brush.faces.size() < 4) {
                add(ValidationSeverity::Error, ei, bi, no_index,
                    "brush has fewer than four faces");
            }
            for (std::size_t fi = 0; fi < brush.faces.size(); ++fi) {
                const auto& face = brush.faces[fi];
                if (face.texture.empty()) {
                    add(ValidationSeverity::Error, ei, bi, fi,
                        "face has an empty texture name");
                }
                if (!finite_face(face)) {
                    add(ValidationSeverity::Error, ei, bi, fi,
                        "face contains invalid texture projection values");
                }
                const auto& a = face.points[0];
                const auto& b = face.points[1];
                const auto& c = face.points[2];
                const double abx = static_cast<double>(b.x) - a.x;
                const double aby = static_cast<double>(b.y) - a.y;
                const double abz = static_cast<double>(b.z) - a.z;
                const double acx = static_cast<double>(c.x) - a.x;
                const double acy = static_cast<double>(c.y) - a.y;
                const double acz = static_cast<double>(c.z) - a.z;
                const double nx = aby * acz - abz * acy;
                const double ny = abz * acx - abx * acz;
                const double nz = abx * acy - aby * acx;
                if (std::isfinite(nx) && std::isfinite(ny) && std::isfinite(nz) &&
                    nx * nx + ny * ny + nz * nz < 1.0e-8) {
                    add(ValidationSeverity::Error, ei, bi, fi,
                        "face points are collinear or coincident");
                }
            }
        }
    }

    if (worldspawn_count != 1) {
        add(ValidationSeverity::Error, no_index, no_index, no_index,
            "expected exactly one worldspawn entity");
    }
    return issues;
}

} // namespace goldsrc::map
