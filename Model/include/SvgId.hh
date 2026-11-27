#pragma once

#include <array>
#include <cstddef>
#include <string_view>

// SVG ids are XML names: they have no whitespace, start with a name-start character and
// continue with name characters. Non-ASCII bytes are accepted as name characters here;
// ASCII punctuation that XML excludes is not, so a quoted command cannot smuggle a space
// or a quote into an id.
//
// The byte classes are constant tables rather than comparison chains: a lookup is O(1) and
// one table replaces a predicate with five or more short-circuit operators.
namespace svg_id_detail {

constexpr std::size_t byte_index(char character) {
    return static_cast<unsigned char>(character);
}

constexpr void mark_bytes(std::array<bool, 256>& table, std::size_t first,
                          std::size_t last) {
    for (std::size_t index = first; index <= last; ++index) table[index] = true;
}

constexpr std::array<bool, 256> start_table() {
    std::array<bool, 256> table{};
    mark_bytes(table, 'A', 'Z');
    mark_bytes(table, 'a', 'z');
    table[byte_index('_')] = true;
    table[byte_index(':')] = true;
    mark_bytes(table, 0x80, 0xFF);
    return table;
}

constexpr std::array<bool, 256> character_table() {
    std::array<bool, 256> table = start_table();
    mark_bytes(table, '0', '9');
    table[byte_index('-')] = true;
    table[byte_index('.')] = true;
    return table;
}

}  // namespace svg_id_detail

inline bool svg_id_start(char character) {
    static constexpr std::array<bool, 256> table = svg_id_detail::start_table();
    return table[svg_id_detail::byte_index(character)];
}

inline bool svg_id_character(char character) {
    static constexpr std::array<bool, 256> table =
        svg_id_detail::character_table();
    return table[svg_id_detail::byte_index(character)];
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
