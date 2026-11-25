#pragma once

#include <optional>
#include <string_view>

#include "SVGNode.hh"

// Value syntax shared by the core frontend and operation DLLs. It reads the text forms an
// operation may carry and returns only typed model values.
namespace svg_editor::operation {

std::optional<LengthPercentage> parse_length(std::string_view text);
std::optional<Color> parse_color(std::string_view text);
std::optional<float> parse_number(std::string_view text);

}  // namespace svg_editor::operation
