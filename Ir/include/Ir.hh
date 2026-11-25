#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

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

struct Report {
    std::string operation;
    std::optional<Entity> target;
    std::optional<Entity> parent;
    std::vector<Property> properties;
    std::size_t count = 0;
    std::string summary;
};

struct Failure {
    std::string plugin;
    std::string code;
    std::string message;
};

inline bool valid_type_id(std::string_view id) {
    const std::size_t dot = id.find('.');
    return dot != std::string_view::npos && dot != 0 && dot + 1 < id.size() &&
           id.find_first_of(" \t\r\n") == std::string_view::npos;
}

}  // namespace svg_editor::ir
