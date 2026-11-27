#include "Brief.hh"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "TextValue.hh"

namespace svg_editor::ir {

namespace {

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

using Formatter =
    std::optional<std::string> (*)(const Property& property);

std::optional<std::string> quoted_property(const Property& property) {
    const std::string* value = std::get_if<std::string>(&property.value);
    if (value == nullptr) return std::nullopt;
    return property.name + "=" + quoted(*value);
}

std::optional<std::string> points_property(const Property& property) {
    const auto* value =
        std::get_if<std::vector<Shape::Point>>(&property.value);
    if (value == nullptr) return std::nullopt;
    return "points=" + quoted(points_text(*value, false));
}

std::optional<std::string> view_box_property(const Property& property) {
    if (const auto* value =
            std::get_if<Container::ViewBox>(&property.value)) {
        return "viewBox=" + quoted(to_text(*value));
    }
    if (const auto* value = std::get_if<std::string>(&property.value)) {
        return "viewBox=" + quoted(*value);
    }
    return std::nullopt;
}

const StringMap<Formatter>& property_formatters() {
    static const StringMap<Formatter> values{
        {"xmlns", &quoted_property},
        {"points", &points_property},
        {"viewBox", &view_box_property},
    };
    return values;
}

std::optional<std::string> special_property_text(const Property& property) {
    const auto found = property_formatters().find(property.name);
    if (found == property_formatters().end()) return std::nullopt;
    return found->second(property);
}

bool dimension_name(std::string_view name) {
    static const std::unordered_set<std::string_view, StringHash, std::equal_to<>>
        names{"width", "height"};
    return names.contains(name);
}

bool text_coordinate_name(std::string_view name) {
    static const std::unordered_set<std::string_view, StringHash, std::equal_to<>>
        names{"x", "y"};
    return names.contains(name);
}

const Property* find_property(const StringMap<const Property*>& by_name,
                              std::string_view name) {
    const auto found = by_name.find(name);
    return found == by_name.end() ? nullptr : found->second;
}

StringMap<const Property*> properties_by_name(const Entity& entity) {
    StringMap<const Property*> by_name;
    by_name.reserve(entity.properties.size());
    for (const Property& property : entity.properties) {
        by_name.try_emplace(property.name, &property);
    }
    return by_name;
}

const LengthPercentage& length_value(const Property& property) {
    return std::get<LengthPercentage>(property.value);
}

std::string side_text(const LengthPercentage& value) {
    std::string text = to_text(value);
    if (std::holds_alternative<Length>(value) &&
        std::get<Length>(value).unit == Length::Unit::UserUnit) {
        text += " user units";
    }
    return text;
}

bool same_length_unit(const LengthPercentage& width,
                      const LengthPercentage& height) {
    return std::holds_alternative<Length>(width) &&
           std::holds_alternative<Length>(height) &&
           std::get<Length>(width).unit == std::get<Length>(height).unit;
}

std::string paired_size_text(const LengthPercentage& width,
                             const LengthPercentage& height) {
    if (!same_length_unit(width, height)) {
        return "(" + side_text(width) + " x " + side_text(height) + ")";
    }
    const Length& w = std::get<Length>(width);
    const Length& h = std::get<Length>(height);
    const std::string suffix =
        w.unit == Length::Unit::UserUnit
            ? " user units"
            : " " + std::string{unit_text(w.unit)};
    return "(" + number_text(w.value) + " x " + number_text(h.value) +
           suffix + ")";
}

std::string side_or_unset(const Property* property) {
    if (property == nullptr) return "unset";
    return side_text(length_value(*property));
}

std::string partial_canvas_text(const Property* width,
                                const Property* height) {
    if (width == nullptr) {
        return "(" + side_or_unset(width) + " x " +
               side_or_unset(height) + ")";
    }
    if (height == nullptr) {
        return "(" + side_or_unset(width) + " x " +
               side_or_unset(height) + ")";
    }
    return {};
}

std::optional<std::string> unsized_canvas_text(const Property* width,
                                               const Property* height) {
    if (width != nullptr) return std::nullopt;
    if (height != nullptr) return std::nullopt;
    return "(unsized)";
}

std::string canvas_size_text(const StringMap<const Property*>& by_name) {
    const Property* width = find_property(by_name, "width");
    const Property* height = find_property(by_name, "height");
    if (std::optional<std::string> unsized =
            unsized_canvas_text(width, height)) {
        return *unsized;
    }
    const std::string partial = partial_canvas_text(width, height);
    if (!partial.empty()) return partial;
    return paired_size_text(length_value(*width), length_value(*height));
}

bool canvas_insertion_position(const Property& property) {
    return dimension_name(property.name) || property.name == "viewBox";
}

std::vector<Property> canvas_display_properties(const Entity& entity,
                                                std::string synthetic_size) {
    std::vector<Property> properties;
    properties.reserve(entity.properties.size() + 1);
    auto insertion = std::ranges::find_if(entity.properties,
                                          canvas_insertion_position);
    properties.insert(properties.end(), entity.properties.begin(), insertion);
    properties.push_back(Property{"", std::move(synthetic_size)});
    for (auto current = insertion; current != entity.properties.end(); ++current) {
        if (!dimension_name(current->name)) properties.push_back(*current);
    }
    return properties;
}

std::optional<std::string> text_position_text(
    const StringMap<const Property*>& by_name) {
    const Property* x = find_property(by_name, "x");
    const Property* y = find_property(by_name, "y");
    if (x == nullptr || y == nullptr) return std::nullopt;
    return "(" + to_text(length_value(*x)) + "," +
           to_text(length_value(*y)) + ")";
}

std::vector<Property> text_display_properties(
    const Entity& entity, const StringMap<const Property*>& by_name) {
    std::vector<Property> properties;
    properties.reserve(entity.properties.size() + 1);
    if (std::optional<std::string> position = text_position_text(by_name)) {
        properties.push_back(Property{"", std::move(*position)});
    }
    for (const Property& property : entity.properties) {
        if (!text_coordinate_name(property.name)) properties.push_back(property);
    }
    return properties;
}

void append_fragment(std::string& target, std::string fragment) {
    if (fragment.empty()) return;
    if (!target.empty()) target += ' ';
    target += std::move(fragment);
}

void append_text_detail(const Entity& entity, std::string& details) {
    if (!entity.text.empty()) {
        append_fragment(details, "text=" + quoted(entity.text));
    }
}

void append_transform_detail(const Entity& entity, std::string& details) {
    const std::string transform = transform_text(entity.transform);
    if (!transform.empty()) {
        append_fragment(details, "transform=" + transform);
    }
}

}  // namespace

std::string escape_for_display(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        if (character == '"' || character == '\\') escaped.push_back('\\');
        escaped.push_back(character);
    }
    return escaped;
}

std::string quote_if_needed(std::string_view text) {
    if (!text.empty() &&
        text.find_first_of(" \t\r\n\"\\") == std::string_view::npos) {
        return std::string{text};
    }
    return "\"" + escape_for_display(text) + "\"";
}

std::string quoted(std::string_view text) {
    return "\"" + escape_for_display(text) + "\"";
}

std::optional<std::string> synthetic_property_text(const Property& property) {
    if (!property.name.empty()) return std::nullopt;
    const std::string* text = std::get_if<std::string>(&property.value);
    if (text == nullptr) return std::nullopt;
    return *text;
}

std::string named_property_text(const Property& property) {
    const std::string prefix =
        property.name.empty() ? std::string{} : property.name + "=";
    return prefix + display_value_text(property.value);
}

std::string property_display_text(const Property& property) {
    if (std::optional<std::string> synthetic =
            synthetic_property_text(property)) {
        return *synthetic;
    }
    if (std::optional<std::string> special = special_property_text(property)) {
        return *special;
    }
    return named_property_text(property);
}

std::vector<Property> root_projection(const Entity& entity) {
    const StringMap<const Property*> by_name = properties_by_name(entity);
    if (by_name.contains("")) return entity.properties;
    return canvas_display_properties(entity, canvas_size_text(by_name));
}

std::vector<Property> text_projection(const Entity& entity) {
    return text_display_properties(entity, properties_by_name(entity));
}

using EntityProjection = std::vector<Property> (*)(const Entity&);

const StringMap<EntityProjection>& entity_projections() {
    static const StringMap<EntityProjection> values{
        {"svg:svg", &root_projection},
        {"svg:text", &text_projection},
        {"svg:tspan", &text_projection},
    };
    return values;
}

std::vector<Property> display_properties(const Entity& entity) {
    const auto projection = entity_projections().find(entity.type);
    if (projection != entity_projections().end()) {
        return projection->second(entity);
    }
    return entity.properties;
}

std::string entity_name(const Entity& entity) {
    std::string text =
        entity.display_name.empty() ? entity.type : entity.display_name;
    if (!entity.id.empty()) text += "#" + quote_if_needed(entity.id);
    return text;
}

std::string entity_details(const Entity& entity) {
    std::string details;
    for (const Property& property : display_properties(entity)) {
        append_fragment(details, property_display_text(property));
    }
    append_text_detail(entity, details);
    append_transform_detail(entity, details);
    return details;
}

std::string entity_brief(const Entity& entity) {
    std::string brief = entity_name(entity);
    append_fragment(brief, entity_details(entity));
    return brief;
}

}  // namespace svg_editor::ir
