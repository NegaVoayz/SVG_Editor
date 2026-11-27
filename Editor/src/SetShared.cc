#include "SetShared.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace svg_editor::editor_set {

namespace {

bool shape_has(const Shape::Kinds& shape, Dimension dimension) {
    using Has = bool (*)(const Shape::Kinds&);
    static constexpr std::array<Has, 5> checks{
        [](const auto& value) {
            return std::holds_alternative<Shape::Rect>(value);
        },
        [](const auto& value) {
            return std::holds_alternative<Shape::Rect>(value);
        },
        [](const auto& value) {
            return std::holds_alternative<Shape::Circle>(value);
        },
        [](const auto& value) {
            return std::holds_alternative<Shape::Ellipse>(value);
        },
        [](const auto& value) {
            return std::holds_alternative<Shape::Ellipse>(value);
        },
    };
    return checks[static_cast<std::size_t>(dimension)](shape);
}

std::optional<Refusal> element_dimension_problem(const SVGNode& element,
                                                 std::string_view attribute,
                                                 const LengthPercentage& value,
                                                 Dimension dimension) {
    if (!std::holds_alternative<Shape>(element.data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(element.data);
    if (!shape_has(shape.specific, dimension)) return std::nullopt;
    return nonnegative(attribute, value);
}

std::optional<Refusal> canvas_problem(const SVGNode& element,
                                      std::string_view attribute,
                                      LengthPercentage value) {
    if (!std::holds_alternative<Container>(element.data)) return std::nullopt;
    const Container& container = std::get<Container>(element.data);
    if (!std::holds_alternative<Container::SVG>(container.specific)) {
        return std::nullopt;
    }
    if (numeric_value(value) <= 0.0F) {
        return fault::NonPositiveCanvas{std::string{attribute}};
    }
    return std::nullopt;
}

std::optional<Refusal> rect_problem(const SVGNode& element,
                                    std::string_view attribute,
                                    const LengthPercentage& value) {
    if (!std::holds_alternative<Shape>(element.data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(element.data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) {
        return std::nullopt;
    }
    return nonnegative(attribute, value);
}

}  // namespace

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

std::optional<Refusal> dimension_if_present(const Transaction& document,
                                            Id node, std::string_view attribute,
                                            const LengthPercentage& value,
                                            Dimension dimension) {
    const std::optional<Node> payload = document.node(node);
    if (!payload) return std::nullopt;
    if (!std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    return element_dimension_problem(std::get<SVGNode>(*payload), attribute,
                                     value, dimension);
}

std::optional<Refusal> stroke_width_problem(const Transaction& document, Id node,
                                            LengthPercentage value) {
    const std::optional<Node> payload = document.node(node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) {
        return std::nullopt;
    }
    return nonnegative(SetStrokeWidth::name, value);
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

std::optional<Refusal> canvas_or_rect_dimension(const Transaction& document,
                                                Id node,
                                                std::string_view attribute,
                                                LengthPercentage value) {
    if (std::optional<Refusal> problem = finite_value(attribute, value)) {
        return problem;
    }
    const std::optional<Node> payload = document.node(node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) {
        return std::nullopt;
    }
    const SVGNode& element = std::get<SVGNode>(*payload);
    if (std::optional<Refusal> problem =
            canvas_problem(element, attribute, value)) {
        return problem;
    }
    return rect_problem(element, attribute, value);
}

std::optional<Refusal> opacity_problem(float value) {
    if (!std::isfinite(value) || value < 0.0F || value > 1.0F) {
        return fault::OpacityOutOfRange{value};
    }
    return std::nullopt;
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
