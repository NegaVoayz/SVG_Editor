#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Document.hh"
#include "Intent.hh"
#include "Naming.hh"
#include "Outcome.hh"
#include "SVGNode.hh"

namespace svg_editor::editor_set {

enum class Dimension {
    W,
    H,
    R,
    Rx,
    Ry,
};

std::optional<Refusal> finite_value(std::string_view attribute,
                                    LengthPercentage value);
std::optional<Refusal> nonnegative(std::string_view attribute,
                                   LengthPercentage value);
std::optional<Refusal> dimension_if_present(const Transaction& document,
                                            Id node, std::string_view attribute,
                                            const LengthPercentage& value,
                                            Dimension dimension);
std::optional<Refusal> stroke_width_problem(const Transaction& document, Id node,
                                            LengthPercentage value);
std::optional<Refusal> view_box_problem(const Container::ViewBox& box);
std::optional<Refusal> canvas_or_rect_dimension(const Transaction& document,
                                                Id node,
                                                std::string_view attribute,
                                                LengthPercentage value);
std::optional<Refusal> opacity_problem(float value);

std::string attribute_value_text(const LengthPercentage& value);
std::string attribute_value_text(float value);
std::string attribute_value_text(const std::string& value);
std::string attribute_value_text(const Paint& value);
std::string attribute_value_text(const std::vector<Shape::Point>& value);
std::string attribute_value_text(const Container::ViewBox& value);
std::string attribute_value_text(Text::Anchor value);
std::string attribute_value_text(const Transform& value);

template<typename T>
std::string attribute_value_text(const T&) = delete;

template<typename Attribute, typename Mutation>
Outcome set_element(Transaction& document, Id node, const Attribute& intent,
                    Mutation mutation) {
    std::optional<Node> payload = document.node(node);
    if (!payload) return refused(Kind::Change, fault::InternalError{});
    if (!std::holds_alternative<SVGNode>(*payload)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{Attribute::name}});
    }
    SVGNode& element = std::get<SVGNode>(*payload);
    if (!mutation(element)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{Attribute::name}});
    }
    document.update(node, std::move(*payload));
    return happened(Kind::Change,
                    event::AttributeSet{name_of(document, node),
                                        std::string{Attribute::name},
                                        attribute_value_text(intent.value)});
}

template<typename Assign>
bool on_shape(SVGNode& element, Assign assign) {
    if (!std::holds_alternative<Shape>(element.data)) return false;
    return assign(std::get<Shape>(element.data));
}

template<typename Attribute, typename Assign>
Outcome set_shape(Transaction& document, Id node, const Attribute& intent,
                  Assign assign) {
    return set_element<Attribute>(
        document, node, intent, [&assign](SVGNode& element) {
            return on_shape(element, assign);
        });
}

bool assign_x(Shape& shape, const LengthPercentage& value);
bool assign_y(Shape& shape, const LengthPercentage& value);
bool assign_w(Shape& shape, const LengthPercentage& value);
bool assign_h(Shape& shape, const LengthPercentage& value);
bool assign_cx(Shape& shape, const LengthPercentage& value);
bool assign_cy(Shape& shape, const LengthPercentage& value);
bool assign_r(Shape& shape, const LengthPercentage& value);
bool assign_rx(Shape& shape, const LengthPercentage& value);
bool assign_ry(Shape& shape, const LengthPercentage& value);
bool assign_x1(Shape& shape, const LengthPercentage& value);
bool assign_y1(Shape& shape, const LengthPercentage& value);
bool assign_x2(Shape& shape, const LengthPercentage& value);
bool assign_y2(Shape& shape, const LengthPercentage& value);
bool assign_points(Shape& shape, const std::vector<Shape::Point>& value);

bool assign_canvas_width(SVGNode& element, MaybeLengthPercentage value);
bool assign_canvas_height(SVGNode& element, MaybeLengthPercentage value);

Outcome set_text(Transaction& document, Id node, const std::string& value,
                 std::string_view attribute);

}  // namespace svg_editor::editor_set
