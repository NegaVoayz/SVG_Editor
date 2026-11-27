#include "BasicSet.hh"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "BasicCommon.hh"
#include "BasicData.hh"
#include "BasicSetSupport.hh"
#include "OperationValues.hh"

namespace svg_editor::basic_plugin {

namespace {

constexpr std::string_view plugin_id = "svg-editor.basic";
using BackendRef = NodeRef;

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

std::optional<ir::Value> parse_length_value(std::string_view text) {
    const std::optional<LengthPercentage> value = ir::parse_length(text);
    if (!value) return std::nullopt;
    return ir::Value{*value};
}

std::optional<ir::Value> parse_paint_value(std::string_view text) {
    const std::optional<Color> value = ir::parse_color(text);
    if (!value) return std::nullopt;
    return ir::Value{Paint{*value}};
}

std::optional<ir::Value> parse_number_value(std::string_view text) {
    const std::optional<float> value = ir::parse_number(text);
    if (!value) return std::nullopt;
    return ir::Value{static_cast<double>(*value)};
}

std::optional<ir::Value> parse_transform_value(std::string_view text) {
    if (text == "none") return ir::Value{Transform{}};
    const std::optional<Transform> value = ir::parse_transform(text);
    if (!value) return std::nullopt;
    return ir::Value{*value};
}

std::optional<ir::Value> parse_view_box_value(std::string_view text) {
    const std::optional<Container::ViewBox> value = ir::parse_view_box(text);
    if (!value) return std::nullopt;
    return ir::Value{*value};
}

std::optional<ir::Value> parse_anchor_value(std::string_view text) {
    const std::optional<Text::Anchor> value = ir::parse_text_anchor(text);
    if (!value) return std::nullopt;
    return ir::Value{*value};
}

std::optional<ir::Value> parse_points_value(std::string_view text) {
    std::optional<std::vector<Shape::Point>> value = ir::parse_points(text);
    if (!value || value->size() < 3) return std::nullopt;
    return ir::Value{std::move(*value)};
}

std::optional<ir::Value> parse_text_value(std::string_view text) {
    return ir::Value{std::string{text}};
}

struct FieldPolicy {
    std::string_view canonical;
    std::optional<ir::Value> (*parse)(std::string_view);
    std::string_view expected;
};

const StringMap<FieldPolicy>& field_policies() {
    static const StringMap<FieldPolicy> values{
        {"x", {"x", &parse_length_value, "a length"}},
        {"y", {"y", &parse_length_value, "a length"}},
        {"w", {"w", &parse_length_value, "a length"}},
        {"width", {"width", &parse_length_value, "a length"}},
        {"h", {"h", &parse_length_value, "a length"}},
        {"height", {"height", &parse_length_value, "a length"}},
        {"cx", {"cx", &parse_length_value, "a length"}},
        {"cy", {"cy", &parse_length_value, "a length"}},
        {"r", {"r", &parse_length_value, "a length"}},
        {"rx", {"rx", &parse_length_value, "a length"}},
        {"ry", {"ry", &parse_length_value, "a length"}},
        {"x1", {"x1", &parse_length_value, "a length"}},
        {"y1", {"y1", &parse_length_value, "a length"}},
        {"x2", {"x2", &parse_length_value, "a length"}},
        {"y2", {"y2", &parse_length_value, "a length"}},
        {"dx", {"dx", &parse_length_value, "a length"}},
        {"dy", {"dy", &parse_length_value, "a length"}},
        {"stroke-width", {"stroke-width", &parse_length_value, "a length"}},
        {"font-size", {"font-size", &parse_length_value, "a length"}},
        {"startOffset", {"startOffset", &parse_length_value, "a length"}},
        {"fill", {"fill", &parse_paint_value, "a paint"}},
        {"stroke", {"stroke", &parse_paint_value, "a paint"}},
        {"class", {"class", &parse_text_value, "text"}},
        {"xmlns", {"xmlns", &parse_text_value, "text"}},
        {"href", {"href", &parse_text_value, "text"}},
        {"text", {"content", &parse_text_value, "text"}},
        {"content", {"content", &parse_text_value, "text"}},
        {"label", {"content", &parse_text_value, "text"}},
        {"opacity", {"opacity", &parse_number_value, "a finite number"}},
        {"transform", {"transform", &parse_transform_value,
                       "an SVG transform list or none"}},
        {"viewBox", {"viewBox", &parse_view_box_value,
                     "four finite numbers with non-negative width and height"}},
        {"text-anchor", {"text-anchor", &parse_anchor_value,
                         "start, middle or end"}},
        {"points", {"points", &parse_points_value,
                    "at least three coordinate pairs"}},
    };
    return values;
}

ir::Result failure(std::string code, std::string message) {
    return svg_editor::basic_plugin::failure(
        std::move(code), std::move(message), std::string{plugin_id});
}

const FieldPolicy* field_policy(std::string_view type,
                                std::string_view name) {
    if (!field_allowed(type, name)) return nullptr;
    const auto policy = field_policies().find(name);
    if (policy == field_policies().end()) return nullptr;
    return &policy->second;
}

ir::Result invalid_value(const ir::SetProperty& property,
                         std::string_view expected) {
    if (property.name == "points") {
        return failure("invalid-value",
                       "a polygon needs at least three coordinate pairs");
    }
    if (property.name == "viewBox") {
        return failure(
            "invalid-value",
            "cannot read '" + property.value +
                "' as a viewBox: four finite numbers with non-negative "
                "width and height");
    }
    return failure(
        "invalid-value",
        "cannot read '" + property.value + "' as " + property.name + ": " +
            std::string{expected});
}

std::expected<const FieldPolicy*, ir::Result> property_policy(
    const interpreter::TargetContext& target,
    const ir::SetProperty& property) {
    if (!target.entity) {
        return std::unexpected(failure(
            "missing-target", "no such shape: " + property.node.id));
    }
    const FieldPolicy* policy = field_policy(target.entity->type, property.name);
    if (policy == nullptr) {
        return std::unexpected(failure(
            "unknown-attribute",
            "unknown attribute: " + quoted_if_needed(property.name)));
    }
    return policy;
}

ir::Result apply_backend_set(const Set& set,
                             interpreter::IntentFlow& intents) {
    const Outcome outcome = intents.execute(TreeIntent{set});
    if (!outcome.ok()) {
        return failure("intent-refused", "the backend refused the property");
    }
    if (const std::optional<ir::Result> result = intents.last_result()) {
        return *result;
    }
    return failure("internal", "the accepted intent produced no result");
}

ir::Result apply_set(const std::optional<Set>& set,
                     interpreter::IntentFlow& intents) {
    if (!set) {
        return failure("internal", "the accepted property has no typed backend form");
    }
    return apply_backend_set(*set, intents);
}

ir::Result write_property(const interpreter::TargetContext& target,
                          const ir::SetProperty& property,
                          const FieldPolicy& policy,
                          interpreter::IntentFlow& intents) {
    const std::optional<ir::Value> value = policy.parse(property.value);
    if (!value) return invalid_value(property, policy.expected);
    return apply_set(
        interpreter::make_set(BackendRef{SvgIdRef{target.entity->id}},
                              policy.canonical,
                              interpreter::field_value_of(*value)),
        intents);
}

ir::Result set_property(const interpreter::TargetContext& target,
                        const ir::SetProperty& property,
                        interpreter::IntentFlow& intents) {
    const std::expected<const FieldPolicy*, ir::Result> policy =
        property_policy(target, property);
    if (!policy) return policy.error();
    return write_property(target, property, **policy, intents);
}

ir::Result apply_tree_intent(const TreeIntent& intent,
                             interpreter::IntentFlow& intents) {
    const Outcome outcome = intents.execute(intent);
    if (!outcome.ok()) {
        return failure("intent-refused", "the backend refused the operation");
    }
    if (const std::optional<ir::Result> result = intents.last_result()) {
        return *result;
    }
    return failure("internal", "the accepted intent produced no result");
}

ir::Result operate_structure(ir::OperationKind,
                             const ir::Operation& operation,
                             const interpreter::TargetContext& target,
                             interpreter::IntentFlow& intents) {
    static_cast<void>(target);
    const std::optional<TreeIntent> intent = structural_intent(operation);
    if (!intent) {
        return failure("unsupported-operation",
                       "basic type does not support this operation");
    }
    return apply_tree_intent(*intent, intents);
}

}  // namespace

ir::Result operate(ir::OperationKind kind, const ir::Operation& operation,
                   const interpreter::TargetContext& target,
                   interpreter::IntentFlow& intents) {
    if (const auto* property = std::get_if<ir::SetProperty>(&operation)) {
        return set_property(target, *property, intents);
    }
    return operate_structure(kind, operation, target, intents);
}

}  // namespace svg_editor::basic_plugin
