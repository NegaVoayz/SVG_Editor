#include "BasicTypes.hh"

#include <array>

namespace svg_editor::basic_plugin {

namespace {

constexpr std::array<std::string_view, 4> rect_fields{"x", "y", "width", "height"};
constexpr std::array<std::string_view, 3> circle_fields{"cx", "cy", "r"};
constexpr std::array<std::string_view, 4> ellipse_fields{"cx", "cy", "rx", "ry"};
constexpr std::array<std::string_view, 4> line_fields{"x1", "y1", "x2", "y2"};
constexpr std::array<std::string_view, 2> text_fields{"x", "y"};
constexpr std::array<std::string_view, 0> no_fields{};

}  // namespace

const TypeSpec svg_type{
    "svg:svg", "svg", {}, {}, no_fields, 1, 0, {}, false};
const TypeSpec rect_type{
    "svg:rect", "rect", "create rect",
    "create rect takes '<id> <x> <y> <w> <h> [fill] [in <gid>]'",
    rect_fields, 5, 1, "fill", false};
const TypeSpec circle_type{
    "svg:circle", "circle", "create circle",
    "create circle takes '<id> <cx> <cy> <r> [fill] [in <gid>]'",
    circle_fields, 4, 1, "fill", false};
const TypeSpec ellipse_type{
    "svg:ellipse", "ellipse", "create ellipse",
    "create ellipse takes '<id> <cx> <cy> <rx> <ry> [fill] [in <gid>]'",
    ellipse_fields, 5, 1, "fill", false};
const TypeSpec line_type{
    "svg:line", "line", "create line",
    "create line takes '<id> <x1> <y1> <x2> <y2> [stroke] [in <gid>]'",
    line_fields, 5, 1, "stroke", false};
const TypeSpec polygon_type{
    "svg:polygon", "polygon", "create polygon",
    "create polygon takes '<id> \"<x,y ...>\" [fill] [in <gid>]', or "
    "'<id> <x> <y> ... [fill] [in <gid>]'",
    no_fields, 2, 0, "fill", false};
const TypeSpec text_type{
    "svg:text", "text", "create text",
    "create text takes '<id> <x> <y> \"content\" [in <gid>]'",
    text_fields, 4, 0, {}, true};
const TypeSpec group_type{
    "svg:g", "g", "create g", "create g takes '<id> [in <gid>]'",
    no_fields, 1, 0, {}, false};
const TypeSpec defs_type{
    "svg:defs", "defs", {}, {}, no_fields, 1, 0, {}, false};
const TypeSpec symbol_type{
    "svg:symbol", "symbol", {}, {}, no_fields, 1, 0, {}, false};
const TypeSpec switch_type{
    "svg:switch", "switch", {}, {}, no_fields, 1, 0, {}, false};
const TypeSpec tspan_type{
    "svg:tspan", "tspan", {}, {}, no_fields, 1, 0, {}, false};
const TypeSpec text_path_type{
    "svg:textPath", "textPath", {}, {}, no_fields, 1, 0, {}, false};

}  // namespace svg_editor::basic_plugin
