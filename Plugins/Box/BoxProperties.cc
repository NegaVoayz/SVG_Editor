#include "BoxCommon.hh"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "../Common/StructuralIntent.hh"

namespace svg_editor::box_plugin {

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
using ValueParser = std::optional<ir::Value> (*)(std::string_view);

ir::Result invalid_property(const ir::SetProperty& property,
                            std::string_view expected) {
    return failure(plugin_id, "invalid-property",
                   "cannot read '" + property.value + "' as " +
                       property.name + ": " + std::string{expected});
}

ir::Result set_geometry(const ir::SetProperty& property,
                        std::string_view id,
                        interpreter::IntentFlow& intents) {
    const std::optional<ir::Value> value =
        plugin_detail::length_value(property.value);
    if (!value) return invalid_property(property, "a length");
    const std::string_view canonical =
        property.name == "width" ? "w"
        : property.name == "height" ? "h"
                                     : property.name;
    if (!write_field(intents, rect_id(id), canonical, *value)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{id} + " updated: " +
                              property.name + "=" + property.value);
}

ir::Result set_text(const ir::SetProperty& property, std::string_view id,
                    interpreter::IntentFlow& intents) {
    if (!plugin_detail::shown(intents, label_id(id))) {
        return failure(plugin_id, "missing-label",
                       "box#" + std::string{id} + " has no label child");
    }
    if (!write_field(intents, label_id(id), "content",
                     *plugin_detail::text_value(property.value))) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{id} +
                              " updated: text=\"" + property.value + "\"");
}

ir::Result set_fill(const ir::SetProperty& property, std::string_view id,
                    interpreter::IntentFlow& intents) {
    const std::optional<ir::Value> value =
        plugin_detail::paint_value(property.value);
    if (!value) return invalid_property(property, "a paint");
    if (!write_field(intents, group_id(id), "fill", *value) ||
        !write_field(intents, rect_id(id), "fill", *value)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{id} + " updated: fill=" +
                              property.value);
}

const StringMap<ValueParser>& group_value_parsers() {
    static const StringMap<ValueParser> parsers{
        {"opacity", &plugin_detail::number_value},
        {"transform", &plugin_detail::transform_value},
        {"stroke", &plugin_detail::paint_value},
        {"stroke-width", &plugin_detail::length_value},
        {"class", &plugin_detail::text_value},
    };
    return parsers;
}

ir::Result set_group_field(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    const auto parser = group_value_parsers().find(property.name);
    if (parser == group_value_parsers().end()) {
        return failure(plugin_id, "unsupported-property",
                       "box#" + std::string{id} + " has no attribute " +
                           property.name);
    }
    const std::optional<ir::Value> value = parser->second(property.value);
    if (!value || !write_field(intents, group_id(id), property.name, *value)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{id} + " updated: " +
                              property.name + "=" + property.value);
}

const StringMap<PropertyHandler>& property_handlers() {
    static const StringMap<PropertyHandler> handlers{
        {"x", &set_geometry},
        {"y", &set_geometry},
        {"w", &set_geometry},
        {"width", &set_geometry},
        {"h", &set_geometry},
        {"height", &set_geometry},
        {"text", &set_text},
        {"content", &set_text},
        {"label", &set_text},
        {"fill", &set_fill},
        {"class", &set_group_field},
        {"opacity", &set_group_field},
        {"transform", &set_group_field},
        {"stroke", &set_group_field},
        {"stroke-width", &set_group_field},
    };
    return handlers;
}

ir::Result set_property(const interpreter::TargetContext& target,
                        const ir::SetProperty& property,
                        interpreter::IntentFlow& intents) {
    if (!target.entity) return failure(plugin_id, "missing-box", "no such shape");
    const std::string& id = target.entity->id;
    const auto handler = property_handlers().find(property.name);
    if (handler == property_handlers().end()) {
        return failure(plugin_id, "unsupported-property",
                       "box#" + id + " has no attribute " + property.name);
    }
    return handler->second(property, id, intents);
}

ir::Result structural(ir::OperationKind kind, const ir::Operation& operation,
                      const interpreter::TargetContext& target,
                      interpreter::IntentFlow& intents) {
    if (kind == ir::OperationKind::Ungroup ||
        kind == ir::OperationKind::Group) {
        return failure(plugin_id, "unsupported-operation",
                       "cannot ungroup interpreted box");
    }
    const std::optional<TreeIntent> intent =
        plugin_detail::structural_intent(operation);
    if (!intent) {
        return failure(plugin_id, "unsupported-operation",
                       "box does not support this operation");
    }
    const Outcome outcome = intents.execute(*intent);
    if (!outcome.ok()) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the operation");
    }
    const std::string_view id =
        target.entity ? target.entity->id : target.type;
    const std::optional<std::string> summary =
        plugin_detail::structural_summary(operation, "box", id);
    if (!summary) {
        return failure(plugin_id, "unsupported-operation",
                       "box has no result message for this operation");
    }
    return success("box", *summary);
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

}  // namespace svg_editor::box_plugin
