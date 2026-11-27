#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "Intent.hh"
#include "Ir.hh"

namespace svg_editor::interpreter {

// Typed values are allowed to exist at the plugin boundary. They must be converted to a
// concrete Set alternative before the Editor sees them.
using FieldValue =
    std::variant<std::string, bool, std::int64_t, double, LengthPercentage,
                 Paint, Transform, std::vector<Shape::Point>,
                 Container::ViewBox, Text::Anchor>;

namespace registration_detail {

template<typename Attribute, typename Value>
std::optional<Set> typed_set(const NodeRef& node, const FieldValue& value) {
    const Value* typed = std::get_if<Value>(&value);
    if (typed == nullptr) return std::nullopt;
    return Set{Attribute{node, *typed}};
}

inline std::optional<Set> opacity_set(const NodeRef& node,
                                      const FieldValue& value) {
    const double* number = std::get_if<double>(&value);
    if (number == nullptr) return std::nullopt;
    return Set{SetOpacity{node, static_cast<float>(*number)}};
}

struct FieldHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

using SetFactory = std::optional<Set> (*)(const NodeRef&, const FieldValue&);
using SetFactoryMap =
    std::unordered_map<std::string_view, SetFactory, FieldHash, std::equal_to<>>;

inline const SetFactoryMap& set_factories() {
    static const SetFactoryMap factories{
        {"x", &typed_set<SetX, LengthPercentage>},
        {"y", &typed_set<SetY, LengthPercentage>},
        {"w", &typed_set<SetW, LengthPercentage>},
        {"h", &typed_set<SetH, LengthPercentage>},
        {"cx", &typed_set<SetCx, LengthPercentage>},
        {"cy", &typed_set<SetCy, LengthPercentage>},
        {"r", &typed_set<SetR, LengthPercentage>},
        {"rx", &typed_set<SetRx, LengthPercentage>},
        {"ry", &typed_set<SetRy, LengthPercentage>},
        {"x1", &typed_set<SetX1, LengthPercentage>},
        {"y1", &typed_set<SetY1, LengthPercentage>},
        {"x2", &typed_set<SetX2, LengthPercentage>},
        {"y2", &typed_set<SetY2, LengthPercentage>},
        {"dx", &typed_set<SetDx, LengthPercentage>},
        {"dy", &typed_set<SetDy, LengthPercentage>},
        {"stroke-width", &typed_set<SetStrokeWidth, LengthPercentage>},
        {"width", &typed_set<SetWidth, LengthPercentage>},
        {"height", &typed_set<SetHeight, LengthPercentage>},
        {"startOffset", &typed_set<SetStartOffset, LengthPercentage>},
        {"font-size", &typed_set<SetFontSize, LengthPercentage>},
        {"xmlns", &typed_set<SetXmlns, std::string>},
        {"viewBox", &typed_set<SetViewBox, Container::ViewBox>},
        {"text-anchor", &typed_set<SetTextAnchor, Text::Anchor>},
        {"class", &typed_set<SetClass, std::string>},
        {"fill", &typed_set<SetFill, Paint>},
        {"stroke", &typed_set<SetStroke, Paint>},
        {"opacity", &opacity_set},
        {"transform", &typed_set<SetTransform, Transform>},
        {"href", &typed_set<SetHref, std::string>},
        {"text", &typed_set<SetText, std::string>},
        {"content", &typed_set<SetContent, std::string>},
        {"label", &typed_set<SetContent, std::string>},
        {"points", &typed_set<SetPoints, std::vector<Shape::Point>>},
    };
    return factories;
}

}  // namespace registration_detail

inline FieldValue field_value_of(const ir::Value& value) {
    return std::visit([](const auto& item) -> FieldValue { return item; }, value);
}

inline std::optional<Set> make_set(const NodeRef& node, std::string_view name,
                                   const FieldValue& value) {
    const auto& factories = registration_detail::set_factories();
    const auto factory = factories.find(name);
    return factory == factories.end() ? std::nullopt
                                      : factory->second(node, value);
}

}  // namespace svg_editor::interpreter
