#pragma once

#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "DataKind.hh"
#include "NodeRef.hh"
#include "SVGNode.hh"

struct SetX {
    static constexpr std::string_view name = "x";
    NodeRef node;
    LengthPercentage value;
};
struct SetY {
    static constexpr std::string_view name = "y";
    NodeRef node;
    LengthPercentage value;
};
struct SetW {
    static constexpr std::string_view name = "w";
    NodeRef node;
    LengthPercentage value;
};
struct SetH {
    static constexpr std::string_view name = "h";
    NodeRef node;
    LengthPercentage value;
};
struct SetCx {
    static constexpr std::string_view name = "cx";
    NodeRef node;
    LengthPercentage value;
};
struct SetCy {
    static constexpr std::string_view name = "cy";
    NodeRef node;
    LengthPercentage value;
};
struct SetR {
    static constexpr std::string_view name = "r";
    NodeRef node;
    LengthPercentage value;
};
struct SetRx {
    static constexpr std::string_view name = "rx";
    NodeRef node;
    LengthPercentage value;
};
struct SetRy {
    static constexpr std::string_view name = "ry";
    NodeRef node;
    LengthPercentage value;
};
struct SetX1 {
    static constexpr std::string_view name = "x1";
    NodeRef node;
    LengthPercentage value;
};
struct SetY1 {
    static constexpr std::string_view name = "y1";
    NodeRef node;
    LengthPercentage value;
};
struct SetX2 {
    static constexpr std::string_view name = "x2";
    NodeRef node;
    LengthPercentage value;
};
struct SetY2 {
    static constexpr std::string_view name = "y2";
    NodeRef node;
    LengthPercentage value;
};
struct SetDx {
    static constexpr std::string_view name = "dx";
    NodeRef node;
    LengthPercentage value;
};
struct SetDy {
    static constexpr std::string_view name = "dy";
    NodeRef node;
    LengthPercentage value;
};
struct SetStrokeWidth {
    static constexpr std::string_view name = "stroke-width";
    NodeRef node;
    LengthPercentage value;
};
struct SetWidth {
    static constexpr std::string_view name = "width";
    NodeRef node;
    LengthPercentage value;
};
struct SetHeight {
    static constexpr std::string_view name = "height";
    NodeRef node;
    LengthPercentage value;
};
struct SetStartOffset {
    static constexpr std::string_view name = "startOffset";
    NodeRef node;
    LengthPercentage value;
};
struct SetXmlns {
    static constexpr std::string_view name = "xmlns";
    NodeRef node;
    std::string value;
};
struct SetViewBox {
    static constexpr std::string_view name = "viewBox";
    NodeRef node;
    Container::ViewBox value;
};
struct SetTextAnchor {
    static constexpr std::string_view name = "text-anchor";
    NodeRef node;
    Text::Anchor value;
};
struct SetFontSize {
    static constexpr std::string_view name = "font-size";
    NodeRef node;
    LengthPercentage value;
};
struct SetClass {
    static constexpr std::string_view name = "class";
    NodeRef node;
    std::string value;
};
struct SetFill {
    static constexpr std::string_view name = "fill";
    NodeRef node;
    Paint value;
};
struct SetStroke {
    static constexpr std::string_view name = "stroke";
    NodeRef node;
    Paint value;
};
struct SetOpacity {
    static constexpr std::string_view name = "opacity";
    NodeRef node;
    float value;
};
struct SetTransform {
    static constexpr std::string_view name = "transform";
    NodeRef node;
    Transform value;
};
struct SetHref {
    static constexpr std::string_view name = "href";
    NodeRef node;
    std::string value;
};
struct SetText {
    static constexpr std::string_view name = "text";
    NodeRef node;
    std::string value;
};
struct SetContent {
    static constexpr std::string_view name = "content";
    NodeRef node;
    std::string value;
};
struct SetPoints {
    static constexpr std::string_view name = "points";
    NodeRef node;
    std::vector<Shape::Point> value;
};
struct SetModelKind {
    static constexpr std::string_view name = "data-kind";
    NodeRef node;
    DataKind value;
};

using Set = std::variant<
    SetX, SetY, SetW, SetH, SetCx, SetCy, SetR, SetRx, SetRy, SetX1, SetY1,
    SetX2, SetY2, SetDx, SetDy, SetStrokeWidth, SetWidth, SetHeight,
    SetStartOffset, SetXmlns, SetViewBox, SetTextAnchor, SetFontSize, SetClass,
    SetFill, SetStroke, SetTransform, SetHref, SetText, SetContent, SetPoints,
    SetOpacity>;
