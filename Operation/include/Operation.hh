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

// A property is deliberately not classified by the front end. The tag and its spelling
// travel together to the interpreter, which offers the assignment to the target type's
// plugin before parsing any core attribute syntax itself.
struct SetProperty {
    EntityRef node;
    std::string name;
    std::string value;
};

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
                 Undo, Redo, Checkout, SetCanvas, Init, ShowTree, Show, ShowHistory, Zoom,
                 Read, Save, ExtensionOperation>;

}  // namespace svg_editor::operation
