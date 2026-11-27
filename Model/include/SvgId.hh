#pragma once

#include <string_view>

// SVG ids are XML names: they have no whitespace, start with a name-start character and
// continue with name characters. Non-ASCII bytes are accepted as name characters here;
// ASCII punctuation that XML excludes is not, so a quoted command cannot smuggle a space
// or a quote into an id.
inline bool svg_id_start(char character) {
    const unsigned char value = static_cast<unsigned char>(character);
    return (value >= 'A' && value <= 'Z') ||
           (value >= 'a' && value <= 'z') || value == '_' || value == ':' ||
           value >= 0x80;
}

inline bool svg_id_character(char character) {
    const unsigned char value = static_cast<unsigned char>(character);
    return svg_id_start(character) || (value >= '0' && value <= '9') ||
           value == '-' || value == '.';
}

inline bool valid_svg_id_rest(std::string_view id) {
    for (const char character : id.substr(1)) {
        if (!svg_id_character(character)) return false;
    }
    return true;
}

inline bool valid_svg_id(std::string_view id) {
    if (id.empty()) return false;
    if (!svg_id_start(id.front())) return false;
    return valid_svg_id_rest(id);
}

// The root element is an <svg>, and `svg` is how a reference names the root. Keeping that
// word free means every id the document holds can also be typed.
inline constexpr std::string_view root_alias = "svg";

inline bool reserved_svg_id(std::string_view id) {
    return id == root_alias;
}
