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
#include "OperationEdits.hh"
#include "SVGNode.hh"

// The closed operation half of the frontend IR. Every operation carries static access and
// level metadata. Plugins extend how a registered type interprets an existing operation;
// they never add alternatives to this variant.
namespace svg_editor::ir {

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
                 ReadProperty, Undo, Redo, Checkout, SetCanvas, Init,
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

using OperationCallback = Result (*)(void*, const Operation&);

// A command supplies this concrete facade while an operation runs. The callback is a
// typed ABI seam, not a polymorphic host object: it owns no vtable and immediately
// re-enters the closed host implementation through the opaque context.
struct ReadFlow {
    void* context = nullptr;
    OperationCallback execute_operation = nullptr;

    Result execute(const Operation& operation) const {
        return execute_operation(context, operation);
    }
};

struct Flow {
    void* context = nullptr;
    OperationCallback execute_operation = nullptr;
    bool can_write = false;

    Result execute(const Operation& operation) const {
        return execute_operation(context, operation);
    }

    [[nodiscard]] bool writable() const { return can_write; }
};

static_assert(!std::is_polymorphic_v<ReadFlow>);
static_assert(!std::is_polymorphic_v<Flow>);

}  // namespace svg_editor::ir
