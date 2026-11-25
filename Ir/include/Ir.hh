#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "History.hh"
#include "SVGNode.hh"

// The data half of the frontend/interpreter protocol. A frontend entity has a runtime type
// id, typed properties, and its own display identity. None of those is a backend storage
// handle or a closed Model payload alternative.
namespace svg_editor::ir {

using TypeId = std::string;
using EntityId = std::string;

enum class ValueKind {
    Text,
    Boolean,
    Integer,
    Number,
    Length,
    Paint,
    Transform,
};

using Value = std::variant<std::string, bool, std::int64_t, double, LengthPercentage, Paint, Transform>;

struct PropertySchema {
    std::string name;
    ValueKind kind;
};

struct TypeDescriptor {
    TypeId id;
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
};

struct TreeView {
    std::vector<TreeRow> rows;
};

struct NodeView {
    Entity entity;
    std::optional<Entity> parent = std::nullopt;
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

struct ZoomView {
    float factor = 1.0F;
};

struct TextValue {
    std::string text;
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

using View = std::variant<TreeView, NodeView, HistoryView, ZoomView, TextValue>;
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
    }
    return false;
}

inline std::optional<std::string> validate_schema(const TypeDescriptor& descriptor) {
    if (!valid_type_id(descriptor.id)) return "invalid frontend type id: " + descriptor.id;
    if (descriptor.display_name.empty()) {
        return "frontend type " + descriptor.id + " has no display name";
    }
    for (std::size_t index = 0; index < descriptor.properties.size(); ++index) {
        const PropertySchema& property = descriptor.properties[index];
        if (property.name.empty() || property.name.find_first_of(" \t\r\n") != std::string::npos) {
            return "invalid property name in " + descriptor.id;
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (descriptor.properties[previous].name == property.name) {
                return "duplicate property '" + property.name + "' in " + descriptor.id;
            }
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
    for (std::size_t index = 0; index < entity.properties.size(); ++index) {
        const Property& property = entity.properties[index];
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (entity.properties[previous].name == property.name) {
                return "entity '" + entity.id + "' repeats property '" + property.name + "'";
            }
        }
        const auto schema = std::find_if(
            descriptor.properties.begin(), descriptor.properties.end(),
            [&](const PropertySchema& candidate) { return candidate.name == property.name; });
        if (schema == descriptor.properties.end()) {
            return "entity '" + entity.id + "' has undeclared property '" + property.name + "'";
        }
        if (!matches_kind(schema->kind, property.value)) {
            return "property '" + property.name + "' has the wrong IR value kind";
        }
    }
    return std::nullopt;
}

inline bool valid_type_id(std::string_view id) {
    const std::size_t dot = id.find('.');
    return dot != std::string_view::npos && dot != 0 && dot + 1 < id.size() &&
           id.find_first_of(" \t\r\n") == std::string_view::npos;
}

}  // namespace svg_editor::ir
