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
#include "BasicOperations.hh"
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

std::optional<ir::Value> parse_length_value(std::string_view text) {
    const std::optional<LengthPercentage> value = ir::parse_length(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

std::optional<ir::Value> parse_paint_value(std::string_view text) {
    const std::optional<Color> value = ir::parse_color(text);
    return value ? std::optional<ir::Value>{Paint{*value}} : std::nullopt;
}

std::optional<ir::Value> parse_number_value(std::string_view text) {
    const std::optional<float> value = ir::parse_number(text);
    return value ? std::optional<ir::Value>{static_cast<double>(*value)}
                 : std::nullopt;
}

std::optional<ir::Value> parse_transform_value(std::string_view text) {
    if (text == "none") return ir::Value{Transform{}};
    const std::optional<Transform> value = ir::parse_transform(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

std::optional<ir::Value> parse_view_box_value(std::string_view text) {
    const std::optional<Container::ViewBox> value = ir::parse_view_box(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

std::optional<ir::Value> parse_anchor_value(std::string_view text) {
    const std::optional<Text::Anchor> value = ir::parse_text_anchor(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

std::optional<ir::Value> parse_points_value(std::string_view text) {
    std::optional<std::vector<Shape::Point>> value = ir::parse_points(text);
    if (!value || value->size() < 3) return std::nullopt;
    return ir::Value{std::move(*value)};
}

std::optional<ir::Value> parse_text_value(std::string_view text) {
    return ir::Value{std::string{text}};
}

template<edit_field::FieldLike Field>
std::optional<Outcome> emit_field(interpreter::IntentFlow& intents,
                                  NodeRef node, const ir::Value& value) {
    using Value = typename Field::value_type;
    const Value* typed = std::get_if<Value>(&value);
    if (typed == nullptr) return std::nullopt;
    return intents.execute(Set<Field>{std::move(node), *typed});
}

template<>
std::optional<Outcome> emit_field<edit_field::Opacity>(
    interpreter::IntentFlow& intents, NodeRef node, const ir::Value& value) {
    const double* typed = std::get_if<double>(&value);
    if (typed == nullptr) return std::nullopt;
    return intents.execute(Set<edit_field::Opacity>{
        std::move(node), static_cast<float>(*typed)});
}

using FieldEmitter = std::optional<Outcome> (*)(
    interpreter::IntentFlow&, NodeRef, const ir::Value&);

struct FieldPolicy {
    std::string_view canonical;
    std::optional<ir::Value> (*parse)(std::string_view);
    std::string_view expected;
    FieldEmitter emit;
};

const StringMap<FieldPolicy>& field_policies() {
    static const StringMap<FieldPolicy> values{
        {"x", {"x", &parse_length_value, "a length", &emit_field<edit_field::X>}},
        {"y", {"y", &parse_length_value, "a length", &emit_field<edit_field::Y>}},
        {"w", {"w", &parse_length_value, "a length", &emit_field<edit_field::W>}},
        {"width", {"width", &parse_length_value, "a length",
                   &emit_field<edit_field::Width>}},
        {"h", {"h", &parse_length_value, "a length", &emit_field<edit_field::H>}},
        {"height", {"height", &parse_length_value, "a length",
                    &emit_field<edit_field::Height>}},
        {"cx", {"cx", &parse_length_value, "a length",
                &emit_field<edit_field::Cx>}},
        {"cy", {"cy", &parse_length_value, "a length",
                &emit_field<edit_field::Cy>}},
        {"r", {"r", &parse_length_value, "a length", &emit_field<edit_field::R>}},
        {"rx", {"rx", &parse_length_value, "a length",
                &emit_field<edit_field::Rx>}},
        {"ry", {"ry", &parse_length_value, "a length",
                &emit_field<edit_field::Ry>}},
        {"x1", {"x1", &parse_length_value, "a length",
                &emit_field<edit_field::X1>}},
        {"y1", {"y1", &parse_length_value, "a length",
                &emit_field<edit_field::Y1>}},
        {"x2", {"x2", &parse_length_value, "a length",
                &emit_field<edit_field::X2>}},
        {"y2", {"y2", &parse_length_value, "a length",
                &emit_field<edit_field::Y2>}},
        {"dx", {"dx", &parse_length_value, "a length",
                &emit_field<edit_field::Dx>}},
        {"dy", {"dy", &parse_length_value, "a length",
                &emit_field<edit_field::Dy>}},
        {"stroke-width", {"stroke-width", &parse_length_value, "a length",
                          &emit_field<edit_field::StrokeWidth>}},
        {"font-size", {"font-size", &parse_length_value, "a length",
                       &emit_field<edit_field::FontSize>}},
        {"startOffset", {"startOffset", &parse_length_value, "a length",
                         &emit_field<edit_field::StartOffset>}},
        {"fill", {"fill", &parse_paint_value, "a paint",
                  &emit_field<edit_field::Fill>}},
        {"stroke", {"stroke", &parse_paint_value, "a paint",
                    &emit_field<edit_field::Stroke>}},
        {"class", {"class", &parse_text_value, "text",
                   &emit_field<edit_field::Class>}},
        {"xmlns", {"xmlns", &parse_text_value, "text",
                   &emit_field<edit_field::Xmlns>}},
        {"href", {"href", &parse_text_value, "text",
                  &emit_field<edit_field::Href>}},
        {"text", {"content", &parse_text_value, "text",
                  &emit_field<edit_field::Content>}},
        {"content", {"content", &parse_text_value, "text",
                     &emit_field<edit_field::Content>}},
        {"label", {"content", &parse_text_value, "text",
                   &emit_field<edit_field::Content>}},
        {"opacity", {"opacity", &parse_number_value, "a finite number",
                     &emit_field<edit_field::Opacity>}},
        {"transform", {"transform", &parse_transform_value,
                       "an SVG transform list or none",
                       &emit_field<edit_field::Transform>}},
        {"viewBox", {"viewBox", &parse_view_box_value,
                     "four finite numbers with non-negative width and height",
                     &emit_field<edit_field::ViewBox>}},
        {"text-anchor", {"text-anchor", &parse_anchor_value,
                         "start, middle or end",
                         &emit_field<edit_field::TextAnchor>}},
        {"points", {"points", &parse_points_value,
                    "at least three coordinate pairs",
                    &emit_field<edit_field::Points>}},
    };
    return values;
}

ir::Result failure(std::string code, std::string message) {
    return svg_editor::basic_plugin::failure(
        std::move(code), std::move(message), std::string{plugin_id});
}

const FieldPolicy* field_policy(std::string_view type, std::string_view name) {
    if (!field_allowed(type, name)) return nullptr;
    const auto policy = field_policies().find(name);
    return policy == field_policies().end() ? nullptr : &policy->second;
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

std::expected<ir::Value, ir::Result> parsed_field(
    const ir::SetProperty& property, const FieldPolicy& policy) {
    const std::optional<ir::Value> value = policy.parse(property.value);
    if (!value) return std::unexpected(invalid_value(property, policy.expected));
    return *value;
}

std::expected<Outcome, ir::Result> emitted_field(
    const interpreter::TargetContext& target, const ir::Value& value,
    const FieldPolicy& policy, interpreter::IntentFlow& intents) {
    const std::optional<Outcome> outcome =
        policy.emit(intents, NodeRef{SvgIdRef{target.entity->id}}, value);
    if (!outcome) {
        return std::unexpected(failure(
            "internal", "the accepted property has no typed backend form"));
    }
    if (!outcome->ok()) {
        return std::unexpected(
            failure("intent-refused", "the backend refused the property"));
    }
    return *outcome;
}

ir::Result field_result(interpreter::IntentFlow& intents) {
    if (const std::optional<ir::Result> result = intents.last_result()) {
        return *result;
    }
    return failure("internal", "the accepted intent produced no result");
}

ir::Result apply_field(const interpreter::TargetContext& target,
                       const ir::SetProperty& property,
                       const FieldPolicy& policy,
                       interpreter::IntentFlow& intents) {
    const std::expected<ir::Value, ir::Result> value =
        parsed_field(property, policy);
    if (!value) return value.error();
    const std::expected<Outcome, ir::Result> outcome =
        emitted_field(target, *value, policy, intents);
    if (!outcome) return outcome.error();
    return field_result(intents);
}

ir::Result set_property(const interpreter::TargetContext& target,
                        const ir::SetProperty& property,
                        interpreter::IntentFlow& intents) {
    const std::expected<const FieldPolicy*, ir::Result> policy =
        property_policy(target, property);
    if (!policy) return policy.error();
    return apply_field(target, property, **policy, intents);
}

}  // namespace

ir::Result operate(ir::OperationKind, const ir::Operation& operation,
                   const interpreter::TargetContext& target,
                   interpreter::IntentFlow& intents) {
    if (const auto* property = std::get_if<ir::SetProperty>(&operation)) {
        return set_property(target, *property, intents);
    }
    return operate_structure(operation, intents);
}

}  // namespace svg_editor::basic_plugin
