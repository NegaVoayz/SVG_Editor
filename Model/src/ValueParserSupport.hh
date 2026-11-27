#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SVGNode.hh"

namespace ModelValue::detail {

std::string_view trimmed(std::string_view text);
std::string ascii_lower(std::string_view text);
std::optional<float> finite_float(double value);
std::optional<float> number(std::string_view text);
std::optional<Length::Unit> unit_of(std::string_view text);
std::optional<uint8_t> hex_byte(char high, char low);
std::optional<Color> rgb_function(std::string_view text);
std::vector<std::string_view> values_of(std::string_view text);

}  // namespace ModelValue::detail
