#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "SVGNode.hh"

// The single text-to-model parser used by the UI, IR and FileSystem. It accepts the
// shared SVG attribute spellings and returns only validated model values.
namespace ModelValue {

std::optional<LengthPercentage> parse_length(std::string_view text);
std::optional<Color> parse_color(std::string_view text);
std::optional<Paint> parse_paint(std::string_view text);
std::optional<float> parse_number(std::string_view text);
std::optional<Transform> parse_transform(std::string_view text);
std::optional<Container::ViewBox> parse_view_box(std::string_view text);
std::optional<Text::Anchor> parse_text_anchor(std::string_view text);
std::optional<std::vector<Shape::Point>> parse_points(std::string_view text);
std::optional<float> parse_opacity(std::string_view text);

}  // namespace ModelValue
