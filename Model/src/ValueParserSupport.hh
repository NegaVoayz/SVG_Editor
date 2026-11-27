#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "SVGNode.hh"

namespace ModelValue::detail {

// The parsers look words up by name; one transparent hash lets a string_view key find an
// entry without materialising a std::string. The alias lives here because the value,
// colour and transform parsers all use the same lookup shape.
struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

std::string_view trimmed(std::string_view text);
std::string ascii_lower(std::string_view text);
std::optional<float> finite_float(double value);
std::optional<float> number(std::string_view text);
std::optional<Length::Unit> unit_of(std::string_view text);
std::optional<uint8_t> hex_byte(char high, char low);
std::optional<Color> rgb_function(std::string_view text);
std::vector<std::string_view> values_of(std::string_view text);

}  // namespace ModelValue::detail
