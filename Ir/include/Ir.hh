#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include "History.hh"
#include "SVGNode.hh"

// The frontend data vocabulary. A frontend entity has a runtime type id, typed properties,
// and its own display identity. None of those is a backend storage handle or a closed
// Model payload alternative. Frontend operations and transaction flows live in
// Operation.hh and use these values.
namespace svg_editor::ir {

using TypeId = std::string;
using EntityId = std::string;

struct EntityRef {
    std::string id;

    [[nodiscard]] bool is_root() const { return id.empty(); }

    static EntityRef root() { return {}; }
    static EntityRef named(std::string value) { return EntityRef{std::move(value)}; }
};

// The only resource granularities an IR operation may name. A compact plugin type is a
// projection of these resources, not another access level.
enum class Access {
    Read,
    Write,
    ReadWrite,
};

enum class Level {
    File,
    Tree,
    Node,
    Property,
};

struct FileRef {
    std::string path;
};

struct TreeRef {
    EntityId root;
};

struct NodeRef {
    EntityId id;
};

struct PropertyRef {
    EntityId node;
    std::string name;
};

using ResourceRef = std::variant<FileRef, TreeRef, NodeRef, PropertyRef>;

enum class ValueKind {
    Text,
    Boolean,
    Integer,
    Number,
    Length,
    Paint,
    Transform,
    Points,
    ViewBox,
    TextAnchor,
};

using Value =
    std::variant<std::string, bool, std::int64_t, double, LengthPercentage, Paint, Transform,
                 std::vector<Shape::Point>, Container::ViewBox, Text::Anchor>;

struct PropertySchema {
    std::string name;
    ValueKind kind;
};

struct TypeDescriptor {
    TypeId id;
    TypeId base_type;
    std::string display_name;
    std::vector<PropertySchema> properties;
};

struct Property {
    std::string name;
    Value value;
};

struct Entity {
    EntityId id;
    TypeId type;
    std::string display_name;
    std::vector<Property> properties;
    std::string text;
    Transform transform = {};
};

struct TreeRow {
    std::size_t depth = 0;
    bool last = true;
    Entity entity;
    std::string brief = {};
};

struct TreeView {
    std::vector<TreeRow> rows;
};

// One visible child level in saved document order. The child entities are projected and
// hidden virtual members have already been removed.
struct ChildrenView {
    Entity parent;
    std::vector<Entity> children;
};

struct NodeView {
    Entity entity;
    std::optional<Entity> parent = std::nullopt;
    std::string brief = {};
};

struct PropertyView {
    PropertyRef property;
    std::optional<Value> value;
};

// One node rendered to the front-end's compact single-line display. The interpreter has
// already run and joined every registered brief contributor, so no front end has to
// reproduce decoration or plugin formatting.
struct BriefView {
    EntityRef node;
    std::string text;
};

struct ChangeView {
    EntityRef node;
    bool changed;
};

enum class DirectoryKind {
    Directory,
    File,
    Other,
};

struct DirectoryEntry {
    std::string name;
    DirectoryKind kind = DirectoryKind::Other;
};

// A direct listing of one directory. `path` is the resolved target even though the
// command does not print it; failures use the same path so callers can locate the
// directory that could not be read.
struct DirectoryView {
    std::string path;
    std::vector<DirectoryEntry> entries;
};

enum class ResultKind {
    View,
    Change,
    Context,
    Unknown,
};

struct HistoryEntryView {
    std::size_t position = 0;
    CommitId commit = 0;
    std::string summary;
};

struct HistoryView {
    CommitId baseline = 0;
    CommitId head = 0;
    std::size_t position = 0;
    std::size_t depth = 0;
    std::size_t limit = 0;
    std::vector<HistoryEntryView> entries;
};

struct Report {
    ResultKind kind = ResultKind::Unknown;
    std::string operation;
    std::optional<Entity> target;
    std::optional<Entity> parent;
    std::vector<Property> properties;
    std::size_t count = 0;
    std::string summary;
    std::optional<HistoryView> timeline;
};

struct Failure {
    ResultKind kind = ResultKind::Unknown;
    std::string plugin;
    std::string code;
    std::string message;

    Failure() = default;
    Failure(std::string owner, std::string failure_code, std::string sentence)
        : plugin{std::move(owner)}, code{std::move(failure_code)}, message{std::move(sentence)} {}
    Failure(ResultKind result_kind, std::string owner, std::string failure_code,
            std::string sentence)
        : kind{result_kind}, plugin{std::move(owner)}, code{std::move(failure_code)},
          message{std::move(sentence)} {}
};

using View =
    std::variant<TreeView, ChildrenView, NodeView, PropertyView, BriefView,
                 HistoryView, ChangeView, DirectoryView>;
using ResultValue = std::variant<View, Report, Failure>;

struct Result {
    ResultKind kind = ResultKind::Unknown;
    ResultValue result;

    [[nodiscard]] bool ok() const { return !std::holds_alternative<Failure>(result); }
};

inline bool valid_type_id(std::string_view id);

inline bool matches_kind(ValueKind kind, const Value& value) {
    switch (kind) {
        case ValueKind::Text: return std::holds_alternative<std::string>(value);
        case ValueKind::Boolean: return std::holds_alternative<bool>(value);
        case ValueKind::Integer: return std::holds_alternative<std::int64_t>(value);
        case ValueKind::Number: return std::holds_alternative<double>(value);
        case ValueKind::Length: return std::holds_alternative<LengthPercentage>(value);
        case ValueKind::Paint: return std::holds_alternative<Paint>(value);
        case ValueKind::Transform: return std::holds_alternative<Transform>(value);
        case ValueKind::Points: return std::holds_alternative<std::vector<Shape::Point>>(value);
        case ValueKind::ViewBox: return std::holds_alternative<Container::ViewBox>(value);
        case ValueKind::TextAnchor: return std::holds_alternative<Text::Anchor>(value);
    }
    return false;
}

inline std::optional<std::string> validate_schema(const TypeDescriptor& descriptor) {
    if (!valid_type_id(descriptor.id)) return "invalid frontend type id: " + descriptor.id;
    if (!valid_type_id(descriptor.base_type)) {
        return "frontend type " + descriptor.id + " has an invalid base type";
    }
    if (descriptor.display_name.empty()) {
        return "frontend type " + descriptor.id + " has no display name";
    }
    std::unordered_set<std::string_view> names;
    names.reserve(descriptor.properties.size());
    for (const PropertySchema& property : descriptor.properties) {
        if (property.name.empty() || property.name.find_first_of(" \t\r\n") != std::string::npos) {
            return "invalid property name in " + descriptor.id;
        }
        if (!names.insert(property.name).second) {
            return "duplicate property '" + property.name + "' in " + descriptor.id;
        }
    }
    return std::nullopt;
}

inline std::optional<std::string> validate_entity(const TypeDescriptor& descriptor,
                                                  const Entity& entity) {
    if (entity.type != descriptor.id) {
        return "entity '" + entity.id + "' has type " + entity.type + ", expected " +
               descriptor.id;
    }
    std::unordered_map<std::string_view, ValueKind> schema;
    schema.reserve(descriptor.properties.size());
    for (const PropertySchema& property : descriptor.properties) {
        schema.emplace(property.name, property.kind);
    }
    std::unordered_set<std::string_view> names;
    names.reserve(entity.properties.size());
    for (const Property& property : entity.properties) {
        if (!names.insert(property.name).second) {
            return "entity '" + entity.id + "' repeats property '" + property.name + "'";
        }
        const auto declared = schema.find(property.name);
        if (declared == schema.end()) {
            return "entity '" + entity.id + "' has undeclared property '" + property.name + "'";
        }
        if (!matches_kind(declared->second, property.value)) {
            return "property '" + property.name + "' has the wrong IR value kind";
        }
    }
    return std::nullopt;
}

inline bool valid_type_id(std::string_view id) {
    const std::size_t separator = id.find_first_of(".:");
    return separator != std::string_view::npos && separator != 0 &&
           separator + 1 < id.size() &&
           id.find_first_of(" \t\r\n") == std::string_view::npos;
}

}  // namespace svg_editor::ir
