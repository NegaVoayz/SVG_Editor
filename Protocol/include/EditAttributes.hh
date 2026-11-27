#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "DataKind.hh"
#include "NodeRef.hh"
#include "SVGNode.hh"

namespace svg_editor::edit_field {

#define SVG_EDITOR_LENGTH_FIELD(type, spelling) \
    struct type {                                \
        static constexpr std::string_view name = spelling; \
        using value_type = LengthPercentage;     \
    }

SVG_EDITOR_LENGTH_FIELD(X, "x");
SVG_EDITOR_LENGTH_FIELD(Y, "y");
SVG_EDITOR_LENGTH_FIELD(W, "w");
SVG_EDITOR_LENGTH_FIELD(H, "h");
SVG_EDITOR_LENGTH_FIELD(Cx, "cx");
SVG_EDITOR_LENGTH_FIELD(Cy, "cy");
SVG_EDITOR_LENGTH_FIELD(R, "r");
SVG_EDITOR_LENGTH_FIELD(Rx, "rx");
SVG_EDITOR_LENGTH_FIELD(Ry, "ry");
SVG_EDITOR_LENGTH_FIELD(X1, "x1");
SVG_EDITOR_LENGTH_FIELD(Y1, "y1");
SVG_EDITOR_LENGTH_FIELD(X2, "x2");
SVG_EDITOR_LENGTH_FIELD(Y2, "y2");
SVG_EDITOR_LENGTH_FIELD(Dx, "dx");
SVG_EDITOR_LENGTH_FIELD(Dy, "dy");
SVG_EDITOR_LENGTH_FIELD(StrokeWidth, "stroke-width");
SVG_EDITOR_LENGTH_FIELD(Width, "width");
SVG_EDITOR_LENGTH_FIELD(Height, "height");
SVG_EDITOR_LENGTH_FIELD(StartOffset, "startOffset");
SVG_EDITOR_LENGTH_FIELD(FontSize, "font-size");

#undef SVG_EDITOR_LENGTH_FIELD

struct Xmlns {
    static constexpr std::string_view name = "xmlns";
    using value_type = std::string;
};
struct Class {
    static constexpr std::string_view name = "class";
    using value_type = std::string;
};
struct Href {
    static constexpr std::string_view name = "href";
    using value_type = std::string;
};
struct Text {
    static constexpr std::string_view name = "text";
    using value_type = std::string;
};
struct Content {
    static constexpr std::string_view name = "content";
    using value_type = std::string;
};
struct Fill {
    static constexpr std::string_view name = "fill";
    using value_type = Paint;
};
struct Stroke {
    static constexpr std::string_view name = "stroke";
    using value_type = Paint;
};
struct ViewBox {
    static constexpr std::string_view name = "viewBox";
    using value_type = Container::ViewBox;
};
struct TextAnchor {
    static constexpr std::string_view name = "text-anchor";
    using value_type = ::Text::Anchor;
};
struct Opacity {
    static constexpr std::string_view name = "opacity";
    using value_type = float;
};
struct Transform {
    static constexpr std::string_view name = "transform";
    using value_type = ::Transform;
};
struct Points {
    static constexpr std::string_view name = "points";
    using value_type = std::vector<Shape::Point>;
};

template<typename Field>
concept FieldLike = requires {
    { Field::name } -> std::convertible_to<std::string_view>;
    typename Field::value_type;
};

}  // namespace svg_editor::edit_field

template<svg_editor::edit_field::FieldLike Field>
struct Set {
    using field_type = Field;
    using value_type = typename Field::value_type;
    static constexpr std::string_view name = Field::name;

    NodeRef node;
    value_type value;
};

struct SetModelKind {
    static constexpr std::string_view name = "data-kind";
    NodeRef node;
    DataKind value;
};
