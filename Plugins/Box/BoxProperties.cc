#include "BoxCommon.hh"

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>

#include "../Common/StructuralIntent.hh"

namespace svg_editor::box_plugin {

namespace {

using plugin_detail::failure;
using plugin_detail::success;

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

std::optional<LengthPercentage> parse_length(std::string_view text) {
    return ir::parse_length(text);
}

std::optional<Paint> parse_paint(std::string_view text) {
    const std::optional<Color> color = ir::parse_color(text);
    return color ? std::optional<Paint>{Paint{*color}} : std::nullopt;
}

std::optional<float> parse_number(std::string_view text) {
    return ir::parse_number(text);
}

std::optional<Transform> parse_transform(std::string_view text) {
    if (text == "none") return Transform{};
    return ir::parse_transform(text);
}

std::optional<std::string> parse_text(std::string_view text) {
    return std::string{text};
}

template<edit_field::FieldLike Field, auto Parser>
ir::Result set_typed(const ir::SetProperty& property, NodeRef node,
                     interpreter::IntentFlow& intents,
                     std::string_view expected, std::string_view result_id) {
    using Value = typename Field::value_type;
    const std::optional<Value> value = Parser(property.value);
    if (!value) {
        return failure(plugin_id, "invalid-property",
                       "cannot read '" + property.value + "' as " +
                           property.name + ": " + std::string{expected});
    }
    if (!plugin_detail::write_field<Field>(intents, std::move(node), *value)) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{result_id} + " updated: " +
                              property.name + "=" + property.value);
}

template<edit_field::FieldLike Field, auto Parser>
ir::Result set_rect_length(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    return set_typed<Field, Parser>(
        property, NodeRef{SvgIdRef{rect_id(id)}}, intents, "a length", id);
}

bool has_label(interpreter::IntentFlow& intents, std::string_view id) {
    const std::optional<ChildrenView> group = plugin_detail::children(intents, id);
    if (!group) return false;
    return std::ranges::any_of(
        group->children, [&](const ChildView& child) {
            return plugin_detail::child_named(child, label_id(id));
        });
}

ir::Result set_label(const ir::SetProperty& property, std::string_view id,
                     interpreter::IntentFlow& intents) {
    const NodeRef label{SvgIdRef{label_id(id)}};
    if (!has_label(intents, id)) {
        return failure(plugin_id, "missing-label",
                       "box#" + std::string{id} + " has no label child");
    }
    if (!plugin_detail::write_field<edit_field::Content>(
            intents, label, std::string{property.value})) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{id} +
                              " updated: text=\"" + property.value + "\"");
}

ir::Result set_fill(const ir::SetProperty& property, std::string_view id,
                    interpreter::IntentFlow& intents) {
    const std::optional<Paint> paint = parse_paint(property.value);
    if (!paint) {
        return failure(plugin_id, "invalid-property",
                       "cannot read '" + property.value +
                           "' as fill: a paint");
    }
    const bool written = [&] {
        return
        plugin_detail::write_field<edit_field::Fill>(
            intents, NodeRef{SvgIdRef{group_id(id)}}, *paint) &&
        plugin_detail::write_field<edit_field::Fill>(
            intents, NodeRef{SvgIdRef{rect_id(id)}}, *paint);
    }();
    if (!written) {
        return failure(plugin_id, "intent-refused",
                       "the backend refused the property");
    }
    return success("box", "box#" + std::string{id} +
                              " updated: fill=" + property.value);
}

template<edit_field::FieldLike Field, auto Parser>
ir::Result set_group_value(const ir::SetProperty& property,
                           std::string_view id,
                           interpreter::IntentFlow& intents) {
    return set_typed<Field, Parser>(
        property, NodeRef{SvgIdRef{group_id(id)}}, intents,
        "a typed value", id);
}

const StringMap<PropertyHandler>& property_handlers() {
    static const StringMap<PropertyHandler> handlers{
        {"x", &set_rect_length<edit_field::X, parse_length>},
        {"y", &set_rect_length<edit_field::Y, parse_length>},
        {"w", &set_rect_length<edit_field::W, parse_length>},
        {"width", &set_rect_length<edit_field::W, parse_length>},
        {"h", &set_rect_length<edit_field::H, parse_length>},
        {"height", &set_rect_length<edit_field::H, parse_length>},
        {"text", &set_label},
        {"content", &set_label},
        {"label", &set_label},
        {"fill", &set_fill},
        {"class",
         &set_group_value<edit_field::Class, parse_text>},
        {"opacity",
         &set_group_value<edit_field::Opacity, parse_number>},
        {"transform",
         &set_group_value<edit_field::Transform, parse_transform>},
        {"stroke",
         &set_group_value<edit_field::Stroke, parse_paint>},
        {"stroke-width",
         &set_group_value<edit_field::StrokeWidth, parse_length>},
    };
    return handlers;
}

ir::Result set_property(const interpreter::TargetContext& target,
                        const ir::SetProperty& property,
                        interpreter::IntentFlow& intents) {
    if (!target.entity) {
        return failure(plugin_id, "missing-box", "no such shape");
    }
    const std::string& id = target.entity->id;
    const auto handler = property_handlers().find(property.name);
    if (handler == property_handlers().end()) {
        return failure(plugin_id, "unsupported-property",
                       "box#" + id + " has no attribute " + property.name);
    }
    return handler->second(property, id, intents);
}

std::expected<Outcome, ir::Result> structural_execution(
    const ir::Operation& operation, interpreter::IntentFlow& intents) {
    const std::optional<Outcome> outcome =
        plugin_detail::execute_structural(operation, intents);
    if (!outcome) {
        return std::unexpected(failure(plugin_id, "unsupported-operation",
                                       "box does not support this operation"));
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
        plugin_detail::structural_summary(operation, "box",
                                          target_label(target));
    if (!summary) {
        return std::unexpected(failure(
            plugin_id, "unsupported-operation",
            "box has no result message for this operation"));
    }
    return *summary;
}

ir::Result structural(ir::OperationKind kind, const ir::Operation& operation,
                      const interpreter::TargetContext& target,
                      interpreter::IntentFlow& intents) {
    static constexpr std::array kinds{ir::OperationKind::Ungroup,
                                      ir::OperationKind::Group};
    if (std::ranges::contains(kinds, kind)) {
        return failure(plugin_id, "unsupported-operation",
                       "cannot ungroup interpreted box");
    }
    const std::expected<std::string, ir::Result> summary =
        structural_result(operation, target, intents);
    if (!summary) {
        return summary.error();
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
