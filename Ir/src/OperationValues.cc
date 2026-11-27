#include "OperationValues.hh"

#include "ValueParser.hh"

namespace svg_editor::ir {

std::optional<LengthPercentage> parse_length(std::string_view text) {
    return ModelValue::parse_length(text);
}

std::optional<Color> parse_color(std::string_view text) {
    return ModelValue::parse_color(text);
}

std::optional<float> parse_number(std::string_view text) {
    return ModelValue::parse_number(text);
}

std::optional<Transform> parse_transform(std::string_view text) {
    return ModelValue::parse_transform(text);
}

std::optional<Container::ViewBox> parse_view_box(std::string_view text) {
    return ModelValue::parse_view_box(text);
}

std::optional<Text::Anchor> parse_text_anchor(std::string_view text) {
    return ModelValue::parse_text_anchor(text);
}

std::optional<std::vector<Shape::Point>> parse_points(std::string_view text) {
    return ModelValue::parse_points(text);
}

}  // namespace svg_editor::ir
