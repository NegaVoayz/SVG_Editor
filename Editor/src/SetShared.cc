#include "SetSupport.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace svg_editor::editor_set {

std::optional<Refusal> finite_value(std::string_view attribute,
                                    LengthPercentage value) {
    if (!is_finite(value)) return fault::NonFiniteValue{std::string{attribute}};
    return std::nullopt;
}

std::optional<Refusal> nonnegative(std::string_view attribute,
                                   LengthPercentage value) {
    if (std::optional<Refusal> problem = finite_value(attribute, value)) {
        return problem;
    }
    if (numeric_value(value) < 0.0F) {
        return fault::NegativeDimension{std::string{attribute}};
    }
    return std::nullopt;
}

std::optional<Refusal> view_box_problem(const Container::ViewBox& box) {
    const std::array<float, 4> values{box.min_x, box.min_y, box.width,
                                      box.height};
    if (std::ranges::find_if(values, [](float value) {
            return !std::isfinite(value);
        }) != values.end()) {
        return fault::NonFiniteValue{"viewBox"};
    }
    if (std::ranges::find_if(values, [](float value) {
            return value < 0.0F;
        }) != values.end()) {
        return fault::NegativeDimension{"viewBox"};
    }
    return std::nullopt;
}

bool valid_opacity(float value) {
    return std::isfinite(value) && 0.0F <= value && value <= 1.0F;
}

std::optional<Refusal> opacity_problem(float value) {
    return valid_opacity(value)
               ? std::nullopt
               : std::optional<Refusal>{fault::OpacityOutOfRange{value}};
}

std::string attribute_value_text(const LengthPercentage& value) {
    return to_text(value);
}
std::string attribute_value_text(float value) { return number_text(value); }
std::string attribute_value_text(const std::string& value) { return value; }
std::string attribute_value_text(const Paint& value) { return to_text(value); }
std::string attribute_value_text(const std::vector<Shape::Point>& value) {
    return points_text(value, false);
}
std::string attribute_value_text(const Container::ViewBox& value) {
    return to_text(value);
}
std::string attribute_value_text(Text::Anchor value) {
    return std::string{text_anchor_text(value)};
}
std::string attribute_value_text(const Transform& value) {
    const std::string text = to_text(value);
    return text.empty() ? std::string{"none"} : text;
}

}  // namespace svg_editor::editor_set
