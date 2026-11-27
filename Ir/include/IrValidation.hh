#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "Ir.hh"

namespace svg_editor::ir {

template<typename T>
bool holds_kind(const Value& value) {
    return std::holds_alternative<T>(value);
}

inline bool matches_kind(ValueKind kind, const Value& value) {
    using Matcher = bool (*)(const Value&);
    static constexpr std::array<Matcher, 10> matchers{
        &holds_kind<std::string>,
        &holds_kind<bool>,
        &holds_kind<std::int64_t>,
        &holds_kind<double>,
        &holds_kind<LengthPercentage>,
        &holds_kind<Paint>,
        &holds_kind<Transform>,
        &holds_kind<std::vector<Shape::Point>>,
        &holds_kind<Container::ViewBox>,
        &holds_kind<Text::Anchor>,
    };
    const auto index = static_cast<std::size_t>(kind);
    return index < matchers.size() && matchers[index](value);
}

inline std::optional<std::string> problem_if(bool condition,
                                             std::string message) {
    if (condition) return message;
    return std::nullopt;
}

template<std::size_t Size>
inline std::optional<std::string> first_problem(
    const std::array<std::optional<std::string>, Size>& problems) {
    for (const std::optional<std::string>& problem : problems) {
        if (problem) return problem;
    }
    return std::nullopt;
}

inline std::optional<std::size_t> type_separator(std::string_view id) {
    const std::size_t separator = id.find_first_of(".:");
    if (separator == std::string_view::npos || separator == 0) return std::nullopt;
    return separator;
}

inline bool valid_type_id(std::string_view id) {
    const std::optional<std::size_t> separator = type_separator(id);
    if (!separator || *separator + 1 >= id.size()) return false;
    return id.find_first_of(" \t\r\n") == std::string_view::npos;
}

inline bool valid_property_name(std::string_view name) {
    return !name.empty() && name.find_first_of(" \t\r\n") == std::string::npos;
}

inline std::optional<std::string> property_schema_problem(
    const TypeDescriptor& descriptor,
    std::unordered_set<std::string_view>& names,
    const PropertySchema& property) {
    if (!valid_property_name(property.name)) {
        return "invalid property name in " + descriptor.id;
    }
    if (!names.insert(property.name).second) {
        return "duplicate property '" + property.name + "' in " + descriptor.id;
    }
    return std::nullopt;
}

inline std::optional<std::string> type_header_problem(
    const TypeDescriptor& descriptor) {
    return first_problem(std::array{
        problem_if(!valid_type_id(descriptor.id),
                   "invalid frontend type id: " + descriptor.id),
        problem_if(!valid_type_id(descriptor.base_type),
                   "frontend type " + descriptor.id +
                       " has an invalid base type"),
        problem_if(descriptor.display_name.empty(),
                   "frontend type " + descriptor.id + " has no display name"),
    });
}

inline std::optional<std::string> validate_schema(
    const TypeDescriptor& descriptor) {
    if (std::optional<std::string> problem = type_header_problem(descriptor)) {
        return problem;
    }
    std::unordered_set<std::string_view> names;
    names.reserve(descriptor.properties.size());
    for (const PropertySchema& property : descriptor.properties) {
        if (std::optional<std::string> problem =
                property_schema_problem(descriptor, names, property)) {
            return problem;
        }
    }
    return std::nullopt;
}

inline std::optional<std::string> declared_property_problem(
    const Entity& entity,
    const std::unordered_map<std::string_view, ValueKind>& schema,
    const Property& property) {
    const auto declared = schema.find(property.name);
    if (declared == schema.end()) {
        return "entity '" + entity.id + "' has undeclared property '" +
               property.name + "'";
    }
    if (!matches_kind(declared->second, property.value)) {
        return "property '" + property.name +
               "' has the wrong IR value kind";
    }
    return std::nullopt;
}

inline std::unordered_map<std::string_view, ValueKind> property_schema(
    const TypeDescriptor& descriptor) {
    std::unordered_map<std::string_view, ValueKind> schema;
    schema.reserve(descriptor.properties.size());
    for (const PropertySchema& property : descriptor.properties) {
        schema.emplace(property.name, property.kind);
    }
    return schema;
}

inline std::optional<std::string> entity_property_problem(
    const Entity& entity,
    const std::unordered_map<std::string_view, ValueKind>& schema,
    std::unordered_set<std::string_view>& names, const Property& property) {
    if (!names.insert(property.name).second) {
        return "entity '" + entity.id + "' repeats property '" +
               property.name + "'";
    }
    return declared_property_problem(entity, schema, property);
}

inline std::optional<std::string> properties_problem(
    const Entity& entity,
    const std::unordered_map<std::string_view, ValueKind>& schema,
    std::unordered_set<std::string_view>& names) {
    for (const Property& property : entity.properties) {
        if (std::optional<std::string> problem =
                entity_property_problem(entity, schema, names, property)) {
            return problem;
        }
    }
    return std::nullopt;
}

inline std::optional<std::string> validate_entity(
    const TypeDescriptor& descriptor, const Entity& entity) {
    if (entity.type != descriptor.id) {
        return "entity '" + entity.id + "' has type " + entity.type +
               ", expected " + descriptor.id;
    }
    const std::unordered_map<std::string_view, ValueKind> schema =
        property_schema(descriptor);
    std::unordered_set<std::string_view> names;
    names.reserve(entity.properties.size());
    return properties_problem(entity, schema, names);
}

}  // namespace svg_editor::ir
