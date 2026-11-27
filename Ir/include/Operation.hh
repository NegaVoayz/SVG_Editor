#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "Exhaustive.hh"
#include "Ir.hh"
#include "SVGNode.hh"

// The closed operation half of the frontend IR. Every operation carries static access and
// level metadata. Plugins extend how a registered type interprets an existing operation;
// they never add alternatives to this variant.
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
    // Appended so the numeric values of the existing plugin-facing operation ids stay
    // stable. This operation is a direct read and never reaches a type handler.
    HasChanged,
    Brief,
    ListDirectory,
};

// A raw SVG payload is introduced by its registered frontend type. The interpreter turns
// the type into the corresponding concrete Model payload without exposing that payload or
// a closed element-kind variant to frontend or plugin code.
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

// A property is deliberately not classified by the front end. The tag and its spelling
// travel together to the target type's SetProperty handler, which owns both field lookup
// and value parsing for that type.
struct SetProperty {
    static constexpr OperationKind kind = OperationKind::SetProperty;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Property;

    EntityRef node;
    std::string name;
    std::string value;
};

// The primitive property commands used by command flows. SetProperty is the parsed
// frontend spelling; these two carry values that a producer has already classified.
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

struct Undo {
    static constexpr OperationKind kind = OperationKind::Undo;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;
};

struct Redo {
    static constexpr OperationKind kind = OperationKind::Redo;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;
};

struct Checkout {
    static constexpr OperationKind kind = OperationKind::Checkout;
    static constexpr Access access = Access::ReadWrite;
    static constexpr Level level = Level::Tree;

    CommitId commit;
    std::optional<std::size_t> limit = std::nullopt;
};

struct SetCanvas {
    static constexpr OperationKind kind = OperationKind::SetCanvas;
    static constexpr Access access = Access::Write;
    static constexpr Level level = Level::File;

    MaybeLengthPercentage width, height;
};

struct Init {
    static constexpr OperationKind kind = OperationKind::Init;
    static constexpr Access access = Access::Write;
    static constexpr Level level = Level::File;

    MaybeLengthPercentage width, height;
};

struct Show {
    static constexpr OperationKind kind = OperationKind::ShowNode;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::Node;

    EntityRef node;
    bool raw = false;
};

struct HasChanged {
    static constexpr OperationKind kind = OperationKind::HasChanged;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::Node;

    EntityRef node;
};

// Read one node's compact display text. Its contributors are pluggable, but the joined
// result is an ordinary IR view so Ui never has to know which plugin decorated it.
struct Brief {
    static constexpr OperationKind kind = OperationKind::Brief;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::Node;

    EntityRef node;
    bool raw = false;
};

// One direct child level. The read-command layer, not a type handler, decides how to
// recurse; this operation only asks for the next bounded fact.
struct ShowChildren {
    static constexpr OperationKind kind = OperationKind::ShowChildren;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::Node;

    EntityRef node;
    bool raw = false;
};

struct ShowHistory {
    static constexpr OperationKind kind = OperationKind::ShowHistory;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::Tree;

    std::optional<std::size_t> limit = std::nullopt;
};

struct Read {
    static constexpr OperationKind kind = OperationKind::ReadFile;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::File;

    std::string path;
};

struct Save {
    static constexpr OperationKind kind = OperationKind::Save;
    static constexpr Access access = Access::Write;
    static constexpr Level level = Level::File;

    std::optional<std::string> path;
};

// Read the direct children of the process's current working directory. This is a
// context query rather than a document query, so it has File level and Read access.
struct ListDirectory {
    static constexpr OperationKind kind = OperationKind::ListDirectory;
    static constexpr Access access = Access::Read;
    static constexpr Level level = Level::File;
};

using Operation =
    std::variant<CreateNode, Delete, Move, ScaleBy, Group, Ungroup, AddTo, Front, Back, SetProperty,
                 ReadProperty, WriteProperty, Undo, Redo, Checkout, SetCanvas, Init,
                 Show, ShowChildren, ShowHistory, Read, Save, HasChanged, Brief,
                 ListDirectory>;

inline OperationKind operation_kind(const Operation& operation) {
    return std::visit([](const auto& value) { return value.kind; }, operation);
}

inline Access operation_access(const Operation& operation) {
    return std::visit([](const auto& value) { return value.access; }, operation);
}

inline Level operation_level(const Operation& operation) {
    return std::visit([](const auto& value) { return value.level; }, operation);
}

// A command supplies this interface while a top-level operation runs. Every query is
// evaluated immediately against the transaction's staged view, and every write is staged
// in the same transaction. The implementer owns commit and rollback.
class Flow {
public:
    virtual ~Flow() = default;
    virtual Result execute(const Operation& operation) = 0;
    [[nodiscard]] virtual bool writable() const = 0;
};

class ReadFlow {
public:
    virtual ~ReadFlow() = default;
    virtual Result execute(const Operation& operation) = 0;
};

}  // namespace svg_editor::ir
