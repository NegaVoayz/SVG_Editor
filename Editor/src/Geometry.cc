// What a move and a scale do to one node's own params. A node that does not own the values
// takes them in its transform instead; that is a Model chain edit, not arithmetic here.
// What a length is worth is Units.cc's business, and this file only asks it.
#include "Geometry.hh"

#include <array>
#include <cmath>
#include <expected>
#include <optional>
#include <variant>

#include "Exhaustive.hh"
#include "Units.hh"

namespace Geometry {

namespace {

std::expected<LengthPercentage, Refusal> moved_axis(LengthPercentage value,
                                                    LengthPercentage delta) {
    const std::optional<LengthPercentage> moved = sum(value, delta);
    if (!moved) {
        return std::unexpected(Refusal{fault::IncompatibleLengths{delta, value}});
    }
    if (!is_finite(*moved)) {
        return std::unexpected(
            Refusal{fault::NonFiniteValue{"moved coordinate"}});
    }
    return *moved;
}

// Adds the offset to both coordinates of one point, and leaves both of them alone when one
// of the two cannot take it.
std::optional<Refusal> move_point(LengthPercentage& x, LengthPercentage dx,
                                  LengthPercentage& y, LengthPercentage dy) {
    const std::expected<LengthPercentage, Refusal> moved_x = moved_axis(x, dx);
    if (!moved_x) return moved_x.error();
    const std::expected<LengthPercentage, Refusal> moved_y = moved_axis(y, dy);
    if (!moved_y) return moved_y.error();
    x = *moved_x;
    y = *moved_y;
    return std::nullopt;
}

std::optional<Refusal> scale_value(LengthPercentage& value, float factor) {
    const LengthPercentage result = scaled(value, factor);
    if (!is_finite(result)) return Refusal{fault::NonFiniteValue{"scaled value"}};
    value = result;
    return std::nullopt;
}

// Every value a shape owns: a rect's corner and sides, a circle's centre and radius, an
// ellipse's two radii, both ends of a line, and every point of a polygon. A shape's
// transform is left alone here for the same reason a translation does not touch one: the
// values are what the shape is made of, and a transform would be a second answer to the
// same question.
struct ScaleShape {
    float factor;

    std::optional<Refusal> operator()(Shape::Rect& rect) const {
        if (std::optional<Refusal> problem = scale_value(rect.x, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(rect.y, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(rect.w, factor)) return problem;
        return scale_value(rect.h, factor);
    }
    std::optional<Refusal> operator()(Shape::Circle& circle) const {
        if (std::optional<Refusal> problem = scale_value(circle.cx, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(circle.cy, factor)) return problem;
        return scale_value(circle.r, factor);
    }
    std::optional<Refusal> operator()(Shape::Ellipse& ellipse) const {
        if (std::optional<Refusal> problem = scale_value(ellipse.cx, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(ellipse.cy, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(ellipse.rx, factor)) return problem;
        return scale_value(ellipse.ry, factor);
    }
    std::optional<Refusal> operator()(Shape::Line& line) const {
        if (std::optional<Refusal> problem = scale_value(line.x1, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(line.y1, factor)) return problem;
        if (std::optional<Refusal> problem = scale_value(line.x2, factor)) return problem;
        return scale_value(line.y2, factor);
    }
    std::optional<Refusal> operator()(Shape::Polygon& polygon) const {
        for (Shape::Point& point : polygon.points) {
            if (std::optional<Refusal> problem = scale_value(point.x, factor)) return problem;
            if (std::optional<Refusal> problem = scale_value(point.y, factor)) return problem;
        }
        return std::nullopt;
    }
    template <class T>
    std::optional<Refusal> operator()(T&) const {
        static_assert(always_false<T>, "no scaling rule for this shape alternative");
        return std::nullopt;
    }
};

struct TranslateShape {
    LengthPercentage dx;
    LengthPercentage dy;

    std::optional<Refusal> operator()(Shape::Rect& rect) const {
        return move_point(rect.x, dx, rect.y, dy);
    }
    std::optional<Refusal> operator()(Shape::Circle& circle) const {
        return move_point(circle.cx, dx, circle.cy, dy);
    }
    std::optional<Refusal> operator()(Shape::Ellipse& ellipse) const {
        return move_point(ellipse.cx, dx, ellipse.cy, dy);
    }
    std::optional<Refusal> operator()(Shape::Line& line) const {
        if (std::optional<Refusal> problem = move_point(line.x1, dx, line.y1, dy)) return problem;
        return move_point(line.x2, dx, line.y2, dy);
    }
    std::optional<Refusal> operator()(Shape::Polygon& polygon) const {
        for (Shape::Point& point : polygon.points) {
            if (std::optional<Refusal> problem = move_point(point.x, dx, point.y, dy)) return problem;
        }
        return std::nullopt;
    }
    template <class T>
    std::optional<Refusal> operator()(T&) const {
        static_assert(always_false<T>, "no translation rule for this shape alternative");
        return std::nullopt;
    }
};

std::optional<Refusal> translate_shape(Shape& shape, LengthPercentage dx, LengthPercentage dy) {
    // Every shape moves its own coordinates and nothing else: a rect its corner, a circle
    // and an ellipse their centre, a line both of its ends, and a polygon every point.
    // Radii and sides stay where they are, because a translation is not a scale.
    return std::visit(TranslateShape{dx, dy}, shape.specific);
}

// A <text>'s x and y are its position; an absent coordinate is the SVG default of zero,
// so the first move gives it the offset itself. A <tspan> or <textPath> with an absent
// coordinate inherits the position before it, so a move changes only coordinates that
// are written; writing an inherited coordinate would break that chain. The dx and dy
// adjustments are relative offsets and are not rewritten by a move.
std::expected<MaybeLengthPercentage, Refusal> moved_present_coordinate(
    const LengthPercentage& present, LengthPercentage delta) {
    const std::optional<LengthPercentage> moved = sum(present, delta);
    if (!moved) {
        return std::unexpected(
            Refusal{fault::IncompatibleLengths{delta, present}});
    }
    if (!is_finite(*moved)) {
        return std::unexpected(
            Refusal{fault::NonFiniteValue{"moved coordinate"}});
    }
    return maybe_length_percentage(*moved);
}

std::expected<MaybeLengthPercentage, Refusal> absent_coordinate(
    LengthPercentage delta, bool owns_origin) {
    if (!owns_origin) return MaybeLengthPercentage{};
    return maybe_length_percentage(delta);
}

std::expected<MaybeLengthPercentage, Refusal> moved_coordinate(
    const MaybeLengthPercentage& target, LengthPercentage delta,
    bool owns_origin) {
    const std::optional<LengthPercentage> present =
        present_length_percentage(target);
    return present ? moved_present_coordinate(*present, delta)
                   : absent_coordinate(delta, owns_origin);
}

std::optional<Refusal> translate_text(Text& text, LengthPercentage dx,
                                      LengthPercentage dy) {
    const bool owns_origin = std::holds_alternative<Text::Wrapper>(text.specific);
    const std::expected<MaybeLengthPercentage, Refusal> moved_x =
        moved_coordinate(text.common.x, dx, owns_origin);
    if (!moved_x) return moved_x.error();
    const std::expected<MaybeLengthPercentage, Refusal> moved_y =
        moved_coordinate(text.common.y, dy, owns_origin);
    if (!moved_y) return moved_y.error();
    text.common.x = *moved_x;
    text.common.y = *moved_y;
    return std::nullopt;
}

std::optional<Refusal> scale_optional(MaybeLengthPercentage& value, float factor) {
    std::optional<LengthPercentage> present = present_length_percentage(value);
    if (!present) return std::nullopt;
    if (std::optional<Refusal> problem = scale_value(*present, factor)) return problem;
    value = maybe_length_percentage(*present);
    return std::nullopt;
}

std::optional<Refusal> scale_each(std::array<MaybeLengthPercentage*, 5> values,
                                  float factor) {
    for (MaybeLengthPercentage* value : values) {
        if (std::optional<Refusal> problem = scale_optional(*value, factor)) {
            return problem;
        }
    }
    return std::nullopt;
}

// Position, relative offsets and font size are all lengths the text owns. Scaling them
// keeps the text at the same place in the parent's coordinate system (the origin stays
// zero) and grows the type with everything else.
std::optional<Refusal> scale_text(Text& text, float factor) {
    if (std::optional<Refusal> problem = scale_each(
            {&text.common.x, &text.common.y, &text.common.dx, &text.common.dy,
             &text.common.font_size},
            factor)) {
        return problem;
    }
    if (std::holds_alternative<Text::Path>(text.specific)) {
        return scale_optional(std::get<Text::Path>(text.specific).startOffset,
                              factor);
    }
    return std::nullopt;
}

}  // namespace

struct TranslateElement {
    LengthPercentage dx;
    LengthPercentage dy;

    std::optional<Refusal> operator()(Shape& shape) const {
        return translate_shape(shape, dx, dy);
    }
    std::optional<Refusal> operator()(Text& text) const {
        return translate_text(text, dx, dy);
    }
    std::optional<Refusal> operator()(Container&) const {
        return Refusal{fault::NoDirectParams{}};
    }
};

std::optional<Refusal> translated_payload(Node& payload, LengthPercentage dx,
                                          LengthPercentage dy) {
    SVGNode* element = std::get_if<SVGNode>(&payload);
    if (element == nullptr) return Refusal{fault::NoDirectParams{}};
    return std::visit(TranslateElement{std::move(dx), std::move(dy)},
                      element->data);
}

std::optional<Refusal> translate_params(Node& payload, LengthPercentage dx,
                                        LengthPercentage dy) {
    if (!is_finite(dx)) return Refusal{fault::NonFiniteValue{"offset x"}};
    if (!is_finite(dy)) return Refusal{fault::NonFiniteValue{"offset y"}};
    return translated_payload(payload, std::move(dx), std::move(dy));
}

bool valid_scale_factor(float factor) {
    return std::isfinite(factor) && factor > 0.0F;
}

struct ScaleElement {
    float factor;

    std::optional<Refusal> operator()(Shape& shape) const {
        return std::visit(ScaleShape{factor}, shape.specific);
    }
    std::optional<Refusal> operator()(Text& text) const {
        return scale_text(text, factor);
    }
    std::optional<Refusal> operator()(Container&) const {
        return Refusal{fault::NoDirectParams{}};
    }
};

std::optional<Refusal> scale_geometry(SVGNode& element, float factor) {
    if (std::optional<Refusal> problem =
            std::visit(ScaleElement{factor}, element.data)) {
        return problem;
    }
    // Stroke width is a drawn dimension like a radius or a side. A scale changes it with
    // the geometry; a transform-based scale already covers it through the transform.
    return scale_optional(element.paint_attr.stroke_width, factor);
}

std::optional<Refusal> scale_params(Node& payload, float factor) {
    // A factor of nothing collapses the node and a negative one mirrors it. Both are things
    // SVG can write, and neither is written here yet, so they are refused rather than
    // approximated - and a factor that is not a number at all lands here too, because "not
    // greater than zero" is what both cases are.
    if (!valid_scale_factor(factor)) {
        return Refusal{fault::ScaleFactorNotPositive{}};
    }
    SVGNode* element = std::get_if<SVGNode>(&payload);
    if (element == nullptr) return Refusal{fault::NoDirectParams{}};
    return scale_geometry(*element, factor);
}

}  // namespace Geometry
