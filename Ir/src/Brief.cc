#include "Brief.hh"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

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

enum class PropertyDisplay {
    Default,
    QuotedText,
    Points,
    ViewBox,
};

const StringMap<PropertyDisplay>& property_displays() {
    static const StringMap<PropertyDisplay> values{
        {"xmlns", PropertyDisplay::QuotedText},
        {"points", PropertyDisplay::Points},
        {"viewBox", PropertyDisplay::ViewBox},
    };
    return values;
}

bool has_name(const std::unordered_set<std::string_view, StringHash, std::equal_to<>>& names,
              std::string_view name) {
    return names.contains(name);
}

const std::unordered_set<std::string_view, StringHash, std::equal_to<>>&
dimension_names() {
    static const std::unordered_set<std::string_view, StringHash, std::equal_to<>>
        values{"width", "height"};
    return values;
}

const std::unordered_set<std::string_view, StringHash, std::equal_to<>>&
text_coordinate_names() {
    static const std::unordered_set<std::string_view, StringHash, std::equal_to<>>
        values{"x", "y"};
    return values;
}

std::string value_text(const Value& value) {
    return std::visit(
        [](const auto& item) -> std::string {
            using T = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::string>) return quote_if_needed(item);
            else if constexpr (std::is_same_v<T, bool>) return item ? "true" : "false";
            else if constexpr (std::is_same_v<T, std::int64_t>) return std::to_string(item);
            else if constexpr (std::is_same_v<T, double>) {
                return number_text(static_cast<float>(item));
            } else if constexpr (std::is_same_v<T, LengthPercentage>) {
                return to_text(item);
            } else if constexpr (std::is_same_v<T, Paint>) {
                return to_text(item);
            } else if constexpr (std::is_same_v<T, std::vector<Shape::Point>>) {
                return points_text(item, false);
            } else if constexpr (std::is_same_v<T, Container::ViewBox>) {
                return to_text(item);
            } else if constexpr (std::is_same_v<T, Text::Anchor>) {
                return std::string{text_anchor_text(item)};
            } else {
                return transform_text(item);
            }
        },
        value);
}

std::string property_text(const Property& property) {
    if (property.name.empty() && std::holds_alternative<std::string>(property.value)) {
        return std::get<std::string>(property.value);
    }
    const auto display = property_displays().find(property.name);
    if (display != property_displays().end()) {
        switch (display->second) {
            case PropertyDisplay::QuotedText:
                if (std::holds_alternative<std::string>(property.value)) {
                    return property.name + "=" +
                           quoted(std::get<std::string>(property.value));
                }
                break;
            case PropertyDisplay::Points:
                if (std::holds_alternative<std::vector<Shape::Point>>(
                        property.value)) {
                    return "points=" +
                           quoted(points_text(
                               std::get<std::vector<Shape::Point>>(property.value),
                               false));
                }
                break;
            case PropertyDisplay::ViewBox:
                if (std::holds_alternative<Container::ViewBox>(property.value)) {
                    return "viewBox=" +
                           quoted(to_text(
                               std::get<Container::ViewBox>(property.value)));
                }
                if (std::holds_alternative<std::string>(property.value)) {
                    return "viewBox=" +
                           quoted(std::get<std::string>(property.value));
                }
                break;
            case PropertyDisplay::Default:
                break;
        }
    }
    return (property.name.empty() ? std::string{} : property.name + "=") +
           value_text(property.value);
}

std::vector<Property> display_properties(const Entity& entity) {
    StringMap<const Property*> by_name;
    for (const Property& property : entity.properties) {
        by_name.try_emplace(property.name, &property);
    }
    const auto find = [&](std::string_view name) -> const Property* {
        const auto found = by_name.find(name);
        return found == by_name.end() ? nullptr : found->second;
    };
    const auto length = [](const Property& property) -> const LengthPercentage& {
        return std::get<LengthPercentage>(property.value);
    };

    std::vector<Property> properties;
    if (entity.type == "svg:svg") {
        if (by_name.contains("")) return entity.properties;
        const Property* width = find("width");
        const Property* height = find("height");
        std::string size;
        if (width == nullptr && height == nullptr) {
            size = "(unsized)";
        } else {
            const auto side = [](const LengthPercentage& value) {
                std::string text = to_text(value);
                if (std::holds_alternative<Length>(value) &&
                    std::get<Length>(value).unit == Length::Unit::UserUnit) {
                    text += " user units";
                }
                return text;
            };
            std::string text;
            if (width != nullptr && height != nullptr &&
                std::holds_alternative<Length>(length(*width)) &&
                std::holds_alternative<Length>(length(*height)) &&
                std::get<Length>(length(*width)).unit ==
                    std::get<Length>(length(*height)).unit) {
                const Length& w = std::get<Length>(length(*width));
                const Length& h = std::get<Length>(length(*height));
                const std::string suffix =
                    w.unit == Length::Unit::UserUnit
                        ? " user units"
                        : " " + std::string{unit_text(w.unit)};
                text = "(" + number_text(w.value) + " x " + number_text(h.value) +
                       suffix + ")";
            } else {
                text = "(" +
                       (width == nullptr ? std::string{"unset"}
                                         : side(length(*width))) +
                       " x " +
                       (height == nullptr ? std::string{"unset"}
                                          : side(length(*height))) +
                       ")";
            }
            size = std::move(text);
        }
        bool inserted = false;
        for (const Property& property : entity.properties) {
            if (has_name(dimension_names(), property.name)) {
                if (!inserted) {
                    properties.push_back({"", size});
                    inserted = true;
                }
                continue;
            }
            if (!inserted && property.name == "viewBox") {
                properties.push_back({"", size});
                inserted = true;
            }
            properties.push_back(property);
        }
        if (!inserted) properties.push_back({"", size});
        return properties;
    }

    if (entity.type == "svg:text" || entity.type == "svg:tspan") {
        const Property* x = find("x");
        const Property* y = find("y");
        if (x != nullptr && y != nullptr) {
            properties.push_back(
                {"", "(" + to_text(length(*x)) + "," + to_text(length(*y)) + ")"});
        }
        for (const Property& property : entity.properties) {
            if (x != nullptr && y != nullptr &&
                has_name(text_coordinate_names(), property.name)) {
                continue;
            }
            properties.push_back(property);
        }
        return properties;
    }
    return entity.properties;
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

std::string entity_name(const Entity& entity) {
    std::string text =
        entity.display_name.empty() ? entity.type : entity.display_name;
    if (!entity.id.empty()) text += "#" + quote_if_needed(entity.id);
    return text;
}

std::string entity_details(const Entity& entity) {
    std::string details;
    for (const Property& property : display_properties(entity)) {
        if (!details.empty()) details += " ";
        details += property_text(property);
    }
    if (!entity.text.empty()) {
        if (!details.empty()) details += " ";
        details += "text=" + quoted(entity.text);
    }
    const std::string transform = transform_text(entity.transform);
    if (!transform.empty()) {
        if (!details.empty()) details += " ";
        details += "transform=" + transform;
    }
    return details;
}

std::string entity_brief(const Entity& entity) {
    std::string brief = entity_name(entity);
    const std::string details = entity_details(entity);
    if (!details.empty()) brief += " " + details;
    return brief;
}

}  // namespace svg_editor::ir
