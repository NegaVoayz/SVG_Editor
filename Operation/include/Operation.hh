#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Ir.hh"
#include "SVGNode.hh"

// The operation half of the frontend/interpreter protocol. These values name frontend
// entities, never Model handles. The interpreter translates this protocol into Planner,
// Editor and FileSystem work. DLLs extend it with generic ExtensionOperation values rather
// than adding alternatives to a closed host C++ variant.
namespace svg_editor::operation {

struct EntityRef {
    std::string id;

    [[nodiscard]] bool is_root() const { return id.empty(); }

    static EntityRef root() { return {}; }
    static EntityRef named(std::string value) { return EntityRef{std::move(value)}; }
};

enum class EditTarget {
    Default,
    Transform,
    Params,
};

enum class EditScope {
    Default,
    Cascade,
    Restrict,
};

struct CreateRect {
    ir::EntityId id;
    LengthPercentage x, y, width, height;
    std::optional<Color> fill;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct CreateCircle {
    ir::EntityId id;
    LengthPercentage cx, cy, r;
    std::optional<Color> fill;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct CreateEllipse {
    ir::EntityId id;
    LengthPercentage cx, cy, rx, ry;
    std::optional<Color> fill;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct CreateLine {
    ir::EntityId id;
    LengthPercentage x1, y1, x2, y2;
    std::optional<Color> stroke;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct CreatePolygon {
    ir::EntityId id;
    std::vector<Shape::Point> points;
    std::optional<Color> fill;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct CreateText {
    ir::EntityId id;
    LengthPercentage x, y;
    std::string content;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct CreateGroup {
    ir::EntityId id;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct Delete {
    EntityRef node;
};

struct Move {
    EntityRef node;
    LengthPercentage dx, dy;
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};

struct ScaleBy {
    EntityRef node;
    float factor;
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};

struct Group {
    ir::EntityId id;
    std::vector<EntityRef> nodes;
};

struct Ungroup {
    EntityRef node;
};

struct AddTo {
    EntityRef parent, node;
};

struct Front {
    EntityRef node;
};

struct Back {
    EntityRef node;
};

#define SVG_EDITOR_LENGTH_SET(NAME, SPELLING)              \
    struct NAME {                                          \
        static constexpr std::string_view name = SPELLING; \
        EntityRef node;                                    \
        LengthPercentage value;                            \
    }

SVG_EDITOR_LENGTH_SET(SetX, "x");
SVG_EDITOR_LENGTH_SET(SetY, "y");
SVG_EDITOR_LENGTH_SET(SetW, "w");
SVG_EDITOR_LENGTH_SET(SetH, "h");
SVG_EDITOR_LENGTH_SET(SetCx, "cx");
SVG_EDITOR_LENGTH_SET(SetCy, "cy");
SVG_EDITOR_LENGTH_SET(SetR, "r");
SVG_EDITOR_LENGTH_SET(SetRx, "rx");
SVG_EDITOR_LENGTH_SET(SetRy, "ry");
SVG_EDITOR_LENGTH_SET(SetX1, "x1");
SVG_EDITOR_LENGTH_SET(SetY1, "y1");
SVG_EDITOR_LENGTH_SET(SetX2, "x2");
SVG_EDITOR_LENGTH_SET(SetY2, "y2");
SVG_EDITOR_LENGTH_SET(SetDx, "dx");
SVG_EDITOR_LENGTH_SET(SetDy, "dy");
SVG_EDITOR_LENGTH_SET(SetStrokeWidth, "stroke-width");
SVG_EDITOR_LENGTH_SET(SetWidth, "width");
SVG_EDITOR_LENGTH_SET(SetHeight, "height");
SVG_EDITOR_LENGTH_SET(SetStartOffset, "startOffset");
SVG_EDITOR_LENGTH_SET(SetFontSize, "font-size");

#undef SVG_EDITOR_LENGTH_SET

struct SetXmlns {
    static constexpr std::string_view name = "xmlns";
    EntityRef node;
    std::string value;
};

struct SetViewBox {
    static constexpr std::string_view name = "viewBox";
    EntityRef node;
    Container::ViewBox value;
};

struct SetTextAnchor {
    static constexpr std::string_view name = "text-anchor";
    EntityRef node;
    Text::Anchor value;
};

struct SetClass {
    static constexpr std::string_view name = "class";
    EntityRef node;
    std::string value;
};

struct SetFill {
    static constexpr std::string_view name = "fill";
    EntityRef node;
    Paint value;
};

struct SetStroke {
    static constexpr std::string_view name = "stroke";
    EntityRef node;
    Paint value;
};

struct SetOpacity {
    static constexpr std::string_view name = "opacity";
    EntityRef node;
    float value;
};

struct SetTransform {
    static constexpr std::string_view name = "transform";
    EntityRef node;
    Transform value;
};

struct SetHref {
    static constexpr std::string_view name = "href";
    EntityRef node;
    std::string value;
};

struct SetText {
    static constexpr std::string_view name = "text";
    EntityRef node;
    std::string value;
};

struct SetContent {
    static constexpr std::string_view name = "content";
    EntityRef node;
    std::string value;
};

struct SetLabel {
    static constexpr std::string_view name = "label";
    EntityRef node;
    std::string value;
};

struct SetPoints {
    static constexpr std::string_view name = "points";
    EntityRef node;
    std::vector<Shape::Point> value;
};

// Core attributes have typed alternatives above. A name outside that table is preserved as
// plugin-owned text so the operation plugin for the target's frontend type can parse and
// translate it. Standard entities still answer an unclaimed property with a typed failure.
struct SetPluginProperty {
    EntityRef node;
    std::string name;
    std::string value;
};

using SetProperty =
    std::variant<SetX, SetY, SetW, SetH, SetCx, SetCy, SetR, SetRx, SetRy, SetX1, SetY1,
                 SetX2, SetY2, SetDx, SetDy, SetStrokeWidth, SetWidth, SetHeight,
                 SetStartOffset, SetFontSize, SetXmlns, SetViewBox, SetTextAnchor, SetClass,
                 SetFill, SetStroke, SetOpacity, SetTransform, SetHref, SetText, SetContent,
                 SetLabel, SetPoints>;

struct Undo {};
struct Redo {};

struct Checkout {
    CommitId commit;
    std::optional<std::size_t> limit = std::nullopt;
};

struct SetCanvas {
    MaybeLengthPercentage width, height;
};

struct Init {
    MaybeLengthPercentage width, height;
};

struct ShowTree {
    EntityRef node = EntityRef::root();
};

struct Show {
    EntityRef node;
};

struct ShowHistory {
    std::optional<std::size_t> limit = std::nullopt;
};

struct Zoom {
    float factor;
};

struct Read {
    std::string path;
};

struct Save {
    std::optional<std::string> path;
};

using Create = std::variant<CreateRect, CreateCircle, CreateEllipse, CreateLine, CreatePolygon,
                            CreateText, CreateGroup>;

struct ExtensionOperation {
    ir::TypeId type;
    std::string name;
    std::vector<std::string> arguments;
};

using Operation =
    std::variant<Create, Delete, Move, ScaleBy, Group, Ungroup, AddTo, Front, Back, SetProperty,
                 SetPluginProperty, Undo, Redo, Checkout, SetCanvas, Init, ShowTree, Show,
                 ShowHistory, Zoom, Read, Save, ExtensionOperation>;

}  // namespace svg_editor::operation
