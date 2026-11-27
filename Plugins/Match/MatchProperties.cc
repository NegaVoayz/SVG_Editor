#include "MatchCommon.hh"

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

ir::Result set_head_radius(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    const std::optional<LengthPercentage> length =
        positive_length(property.value);
    if (!length) {
        return failure(plugin_id, "invalid-size",
                       property.name + " must be greater than zero");
    }
    if (!write_field(intents, head_id(id), "r", *length)) {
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
    if (!write_field(intents, body_id(id), "y", negated(*length)) ||
        !write_field(intents, body_id(id), "h", *length)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("match", "match#" + std::string{id} + " updated: " +
                               property.name + "=" + property.value);
}

ir::Result set_class(const ir::SetProperty& property, std::string_view id,
                     interpreter::IntentFlow& intents) {
    if (!write_field(intents, id, "class", std::string{property.value})) {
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
        !write_field(intents, id, "opacity", static_cast<double>(*value))) {
        return failure(plugin_id, "invalid-opacity",
                       "cannot read '" + property.value + "' as opacity");
    }
    return success("match", "match#" + std::string{id} +
                               " updated: opacity=" + property.value);
}

const StringMap<PropertyHandler>& property_handlers() {
    static const StringMap<PropertyHandler> handlers{
        {"head-radius", &set_head_radius},
        {"body-length", &set_body_length},
        {"class", &set_class},
        {"opacity", &set_opacity},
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

ir::Result structural(ir::OperationKind kind, const ir::Operation& operation,
                      const interpreter::TargetContext& target,
                      interpreter::IntentFlow& intents) {
    if (kind == ir::OperationKind::Ungroup ||
        kind == ir::OperationKind::Group) {
        return failure(plugin_id, "unsupported-operation",
                       "cannot ungroup interpreted match");
    }
    const std::optional<TreeIntent> intent =
        plugin_detail::structural_intent(operation);
    if (!intent) {
        return failure(plugin_id, "unsupported-operation",
                       "match does not support this operation");
    }
    const Outcome outcome = intents.execute(*intent);
    if (!outcome.ok()) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the operation");
    }
    const std::string_view id =
        target.entity ? target.entity->id : target.type;
    const std::optional<std::string> summary =
        plugin_detail::structural_summary(operation, "match", id);
    if (!summary) {
        return failure(plugin_id, "unsupported-operation",
                       "match has no result message for this operation");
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
