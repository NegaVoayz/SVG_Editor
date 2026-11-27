#include "SvgValueReader.hh"

#include "ValueParser.hh"

namespace SvgValueReader {

std::optional<LengthPercentage> length(std::string_view text) {
    return ModelValue::parse_length(text);
}

std::optional<Color> color(std::string_view text) {
    return ModelValue::parse_color(text);
}

std::optional<Paint> paint(std::string_view text) {
    return ModelValue::parse_paint(text);
}

std::optional<Transform> transform(std::string_view text) {
    return ModelValue::parse_transform(text);
}

std::optional<Container::ViewBox> view_box(std::string_view text) {
    return ModelValue::parse_view_box(text);
}

std::optional<Text::Anchor> text_anchor(std::string_view text) {
    return ModelValue::parse_text_anchor(text);
}

std::optional<std::vector<Shape::Point>> points(std::string_view text) {
    return ModelValue::parse_points(text);
}

std::optional<float> opacity(std::string_view text) {
    return ModelValue::parse_opacity(text);
}

}  // namespace SvgValueReader
