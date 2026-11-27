#pragma once

#include <string>
#include <variant>
#include <vector>

#include "Ir.hh"

namespace svg_editor::ir {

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

// Stable operation identities are part of the plugin ABI. They do not replace the
// semantic operation payload; they tell a type handler which operation it received.
enum class OperationKind {
    Init,
    ReadFile,
    Save,
    SetCanvas,
    ShowChildren,
    ShowHistory,
    Undo,
    Redo,
    Checkout,
    CreateNode,
    ShowNode,
    ReadProperty,
    WriteProperty,
    SetProperty,
    Move,
    Scale,
    Delete,
    Ungroup,
    Front,
    Back,
    AddTo,
    Group,
    HasChanged,
    Brief,
    ListDirectory,
};

struct CreateNode {
    static constexpr OperationKind kind = OperationKind::CreateNode;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    ir::EntityId id;
    TypeId type;
    EntityRef parent = EntityRef::root();
    bool parent_named = false;
};

struct Delete {
    static constexpr OperationKind kind = OperationKind::Delete;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    EntityRef node;
};

struct Move {
    static constexpr OperationKind kind = OperationKind::Move;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Node;

    EntityRef node;
    LengthPercentage dx, dy;
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};

struct ScaleBy {
    static constexpr OperationKind kind = OperationKind::Scale;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Node;

    EntityRef node;
    float factor;
    EditTarget target = EditTarget::Default;
    EditScope scope = EditScope::Default;
};

struct Group {
    static constexpr OperationKind kind = OperationKind::Group;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    ir::EntityId id;
    std::vector<EntityRef> nodes;
};

struct Ungroup {
    static constexpr OperationKind kind = OperationKind::Ungroup;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    EntityRef node;
};

struct AddTo {
    static constexpr OperationKind kind = OperationKind::AddTo;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    EntityRef parent, node;
};

struct Front {
    static constexpr OperationKind kind = OperationKind::Front;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    EntityRef node;
};

struct Back {
    static constexpr OperationKind kind = OperationKind::Back;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    EntityRef node;
};

struct SetProperty {
    static constexpr OperationKind kind = OperationKind::SetProperty;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Property;

    EntityRef node;
    std::string name;
    std::string value;
};

struct ReadProperty {
    static constexpr OperationKind kind = OperationKind::ReadProperty;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::Property;

    PropertyRef property;
};

struct WriteProperty {
    static constexpr OperationKind kind = OperationKind::WriteProperty;
    static constexpr Access access = Access::Write;
    static constexpr Level level = Level::Property;

    PropertyRef property;
    Value value;
};

}  // namespace svg_editor::ir
