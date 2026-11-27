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
#include "OperationValues.hh"

namespace svg_editor::basic_plugin {

namespace {

constexpr std::string_view plugin_id = "svg-editor.basic";

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

using BackendRef = NodeRef;

BackendRef backend_ref(const ir::EntityRef& reference) {
    if (reference.is_root()) return BackendRef{RootRef{}};
    return BackendRef{SvgIdRef{reference.id}};
}

EditTarget backend_target(ir::EditTarget target) {
    if (target == ir::EditTarget::Transform) return EditTarget::Transform;
    if (target == ir::EditTarget::Params) return EditTarget::Params;
    return EditTarget::Default;
}

EditScope backend_scope(ir::EditScope scope) {
    if (scope == ir::EditScope::Cascade) return EditScope::Cascade;
    if (scope == ir::EditScope::Restrict) return EditScope::Restrict;
    return EditScope::Default;
}

std::optional<TreeIntent> structural_intent(const ir::Operation& operation) {
    return std::visit(
        [](const auto& value) -> std::optional<TreeIntent> {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, ir::Move>) {
                return TreeIntent{Move{backend_ref(value.node), value.dx, value.dy,
                                       backend_target(value.target),
                                       backend_scope(value.scope)}};
            } else if constexpr (std::is_same_v<T, ir::ScaleBy>) {
                return TreeIntent{ScaleBy{
                    backend_ref(value.node), value.factor,
                    backend_target(value.target), backend_scope(value.scope)}};
            } else if constexpr (std::is_same_v<T, ir::Delete>) {
                return TreeIntent{Delete{backend_ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::Group>) {
                std::vector<NodeRef> nodes;
                nodes.reserve(value.nodes.size());
                for (const ir::EntityRef& node : value.nodes) {
                    nodes.push_back(backend_ref(node));
                }
                return TreeIntent{Group{value.id, std::move(nodes)}};
            } else if constexpr (std::is_same_v<T, ir::Ungroup>) {
                return TreeIntent{Ungroup{backend_ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::AddTo>) {
                return TreeIntent{
                    AddTo{backend_ref(value.parent), backend_ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::Front>) {
                return TreeIntent{Front{backend_ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::Back>) {
                return TreeIntent{Back{backend_ref(value.node)}};
            } else {
                return std::nullopt;
            }
        },
        operation);
}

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

ir::Result set_property(const interpreter::TargetContext& target,
                        const ir::SetProperty& property,
                        interpreter::IntentFlow& intents) {
    if (!target.entity) return failure("missing-target", "no such shape: " +
                                                            property.node.id);
    if (!field_allowed(target.entity->type, property.name)) {
        return failure("unknown-attribute",
                       "unknown attribute: " + quoted_if_needed(property.name));
    }
    const auto policy = field_policies().find(property.name);
    if (policy == field_policies().end()) {
        return failure("unknown-attribute",
                       "unknown attribute: " + quoted_if_needed(property.name));
    }
    const std::optional<ir::Value> value = policy->second.parse(property.value);
    if (!value) {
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
                std::string{policy->second.expected});
    }

    const Outcome outcome = intents.execute(TreeIntent{SetField{
        BackendRef{SvgIdRef{target.entity->id}},
        std::string{policy->second.canonical}, *value}});
    if (!outcome.ok()) {
        return failure("intent-refused", "the backend refused the property");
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
    const Outcome outcome = intents.execute(*intent);
    if (!outcome.ok()) {
        return failure("intent-refused", "the backend refused the operation");
    }
    if (const std::optional<ir::Result> result = intents.last_result()) {
        return *result;
    }
    return failure("internal", "the accepted intent produced no result");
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
