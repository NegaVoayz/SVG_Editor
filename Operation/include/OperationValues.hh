#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "SVGNode.hh"

// Value syntax shared by the front end, interpreter and operation DLLs. It reads the text
// forms an operation may carry and returns only typed model values.
namespace svg_editor::operation {

std::optional<LengthPercentage> parse_length(std::string_view text);
std::optional<Color> parse_color(std::string_view text);
std::optional<float> parse_number(std::string_view text);
std::optional<Transform> parse_transform(std::string_view text);
std::optional<Container::ViewBox> parse_view_box(std::string_view text);
std::optional<Text::Anchor> parse_text_anchor(std::string_view text);
std::optional<std::vector<Shape::Point>> parse_points(std::string_view text);

}  // namespace svg_editor::operation
