#include "MatchCommon.hh"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>

#include "../Common/StructuralIntent.hh"

namespace svg_editor::match_plugin {

namespace {

using plugin_detail::failure;
using plugin_detail::success;
using plugin_detail::write_field;

struct StringHash {
    using is_transparent = void;
    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

using PropertyHandler = ir::Result (*)(const ir::SetProperty&, std::string_view,
                                       interpreter::IntentFlow&);

LengthPercentage negated(const LengthPercentage& value) {
    struct Negate {
        LengthPercentage operator()(const Length& item) const {
            return Length{-item.value, item.unit};
        }
        LengthPercentage operator()(const Percentage& item) const {
            return Percentage{-item.value};
        }
    };
    return std::visit(Negate{}, value);
}

std::optional<LengthPercentage> positive_length(std::string_view text) {
    const std::optional<LengthPercentage> length = ir::parse_length(text);
    if (!length || numeric_value(*length) <= 0.0F) return std::nullopt;
    return length;
}

std::uint8_t color_channel(double value) {
    const double bounded = std::clamp(value, 0.0, 255.0);
    return static_cast<std::uint8_t>(std::lround(bounded));
}

double red_channel(double scaled_temperature) {
    return scaled_temperature <= 66.0
               ? 255.0
               : 329.698727446 *
                     std::pow(scaled_temperature - 60.0, -0.1332047592);
}

double green_channel(double scaled_temperature) {
    return scaled_temperature <= 66.0
               ? 99.4708025861 * std::log(scaled_temperature) - 161.1195681661
               : 288.1221695283 *
                     std::pow(scaled_temperature - 60.0, -0.0755148492);
}

double blue_channel(double scaled_temperature) {
    if (scaled_temperature >= 66.0) return 255.0;
    if (scaled_temperature <= 19.0) return 0.0;
    return 138.5177312231 * std::log(scaled_temperature - 10.0) -
           305.0447927307;
}

Color blackbody(float kelvin) {
    const double scaled_temperature = static_cast<double>(kelvin) / 100.0;
    return Color{Color::RGB{
        color_channel(red_channel(scaled_temperature)),
        color_channel(green_channel(scaled_temperature)),
        color_channel(blue_channel(scaled_temperature))}};
}

std::optional<float> temperature(std::string_view text) {
    const std::optional<float> kelvin = ir::parse_number(text);
    if (!kelvin || std::clamp(*kelvin, 1000.0F, 40000.0F) != *kelvin) {
        return std::nullopt;
    }
    return kelvin;
}

bool write_body(NodeRef body, const LengthPercentage& length,
                interpreter::IntentFlow& intents) {
    return write_field<edit_field::Y>(intents, body, negated(length)) &&
           write_field<edit_field::H>(intents, body, length);
}

ir::Result set_head_radius(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    const std::optional<LengthPercentage> length =
        positive_length(property.value);
    if (!length) {
        return failure(plugin_id, "invalid-size",
                       property.name + " must be greater than zero");
    }
    if (!write_field<edit_field::R>(
            intents, NodeRef{SvgIdRef{head_id(id)}}, *length)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("match", "match#" + std::string{id} + " updated: " +
                               property.name + "=" + property.value);
}

ir::Result set_body_length(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    const std::optional<LengthPercentage> length =
        positive_length(property.value);
    if (!length) {
        return failure(plugin_id, "invalid-size",
                       property.name + " must be greater than zero");
    }
    const NodeRef body{SvgIdRef{body_id(id)}};
    if (!write_body(body, *length, intents)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("match", "match#" + std::string{id} + " updated: " +
                               property.name + "=" + property.value);
}

ir::Result set_class(const ir::SetProperty& property, std::string_view id,
                     interpreter::IntentFlow& intents) {
    if (!write_field<edit_field::Class>(
            intents, NodeRef{SvgIdRef{std::string{id}}},
            std::string{property.value})) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("match", "match#" + std::string{id} +
                               " updated: class=" + property.value);
}

ir::Result set_opacity(const ir::SetProperty& property, std::string_view id,
                       interpreter::IntentFlow& intents) {
    const std::optional<float> value = ir::parse_number(property.value);
    if (!value ||
        !write_field<edit_field::Opacity>(
            intents, NodeRef{SvgIdRef{std::string{id}}}, *value)) {
        return failure(plugin_id, "invalid-opacity",
                       "cannot read '" + property.value + "' as opacity");
    }
    return success("match", "match#" + std::string{id} +
                               " updated: opacity=" + property.value);
}

ir::Result set_temperature(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    const std::optional<float> kelvin = temperature(property.value);
    if (!kelvin) {
        return failure(plugin_id, "invalid-temperature",
                       "temperature must be between 1000 and 40000 K");
    }
    if (!write_field<edit_field::Fill>(
            intents, NodeRef{SvgIdRef{head_id(id)}},
            Paint{blackbody(*kelvin)})) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("match", "match#" + std::string{id} +
                               " updated: temperature=" + property.value);
}

const StringMap<PropertyHandler>& property_handlers() {
    static const StringMap<PropertyHandler> handlers{
        {"head-radius", &set_head_radius},
        {"body-length", &set_body_length},
        {"class", &set_class},
        {"opacity", &set_opacity},
        {"temperature", &set_temperature},
    };
    return handlers;
}

ir::Result set_property(const interpreter::TargetContext& target,
                        const ir::SetProperty& property,
                        interpreter::IntentFlow& intents) {
    if (!target.entity) {
        return failure(plugin_id, "missing-match", "no such shape");
    }
    const std::string& id = target.entity->id;
    const auto handler = property_handlers().find(property.name);
    if (handler == property_handlers().end()) {
        return failure(plugin_id, "unsupported-property",
                       "match#" + id + " has no attribute " + property.name);
    }
    return handler->second(property, id, intents);
}

bool unsupported_grouping(ir::OperationKind kind) {
    static constexpr std::array kinds{ir::OperationKind::Ungroup,
                                      ir::OperationKind::Group};
    return std::ranges::contains(kinds, kind);
}

std::expected<Outcome, ir::Result> structural_execution(
    const ir::Operation& operation, interpreter::IntentFlow& intents) {
    const std::optional<Outcome> outcome =
        plugin_detail::execute_structural(operation, intents);
    if (!outcome) {
        return std::unexpected(failure(plugin_id, "unsupported-operation",
                                       "match does not support this operation"));
    }
    if (!outcome->ok()) {
        return std::unexpected(
            failure(plugin_id, "intent-refused",
                    "the backend refused the operation"));
    }
    return *outcome;
}

std::string_view target_label(const interpreter::TargetContext& target) {
    if (target.entity) return target.entity->id;
    return target.type;
}

std::expected<std::string, ir::Result> structural_result(
    const ir::Operation& operation, const interpreter::TargetContext& target,
    interpreter::IntentFlow& intents) {
    const std::expected<Outcome, ir::Result> outcome =
        structural_execution(operation, intents);
    if (!outcome) return std::unexpected(outcome.error());
    const std::optional<std::string> summary =
        plugin_detail::structural_summary(operation, "match",
                                          target_label(target));
    if (!summary) {
        return std::unexpected(failure(
            plugin_id, "unsupported-operation",
            "match has no result message for this operation"));
    }
    return *summary;
}

ir::Result structural(ir::OperationKind kind, const ir::Operation& operation,
                      const interpreter::TargetContext& target,
                      interpreter::IntentFlow& intents) {
    if (unsupported_grouping(kind)) {
        return failure(plugin_id, "unsupported-operation",
                       "cannot ungroup interpreted match");
    }
    const std::expected<std::string, ir::Result> summary =
        structural_result(operation, target, intents);
    if (!summary) {
        return summary.error();
    }
    return success("match", *summary);
}

}  // namespace

ir::Result operate(ir::OperationKind kind, const ir::Operation& operation,
                   const interpreter::TargetContext& target,
                   interpreter::IntentFlow& intents) {
    if (const auto* property = std::get_if<ir::SetProperty>(&operation)) {
        return set_property(target, *property, intents);
    }
    return structural(kind, operation, target, intents);
}

}  // namespace svg_editor::match_plugin
