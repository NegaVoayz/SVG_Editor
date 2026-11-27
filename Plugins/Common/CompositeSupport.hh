#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Brief.hh"
#include "InterpreterApi.hh"
#include "OperationValues.hh"

namespace svg_editor::plugin_detail {

inline std::optional<NodeView> shown(interpreter::ReadIntentFlow& flow,
                                     std::string_view id) {
    const Outcome outcome =
        flow.execute(ReadIntent{Show{NodeRef{SvgIdRef{std::string{id}}}}});
    if (!outcome.ok()) return std::nullopt;
    const auto* node = std::get_if<NodeView>(&outcome.view());
    return node == nullptr ? std::nullopt : std::optional<NodeView>{*node};
}

inline const ElementShape* shape_of(const NodeView& node) {
    return std::get_if<ElementShape>(&node.shape);
}

inline std::string identity_of(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    return shape == nullptr ? std::string{} : shape->identity_attr.id;
}

inline bool child_of(const NodeView& node, std::string_view parent) {
    return node.parent && node.parent->shape.identity_attr.id == parent;
}

inline std::optional<std::string> group_kind(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    if (shape == nullptr) return std::nullopt;
    const auto* container = std::get_if<ContainerShape>(&shape->data);
    if (container == nullptr) return std::nullopt;
    const auto* group = std::get_if<Container::Group>(&container->specific);
    return group == nullptr ? std::nullopt
                            : std::optional<std::string>{group->data_kind};
}

inline ir::Result failure(std::string_view plugin, std::string code,
                          std::string message) {
    return ir::Result{
        ir::ResultKind::Change,
        ir::Failure{std::string{plugin}, std::move(code), std::move(message)}};
}

inline ir::Result success(std::string operation, std::string summary) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = std::move(operation);
    report.summary = std::move(summary);
    return ir::Result{report.kind, std::move(report)};
}

inline bool write_field(interpreter::IntentFlow& intents,
                        std::string_view node,
                        std::string_view name, ir::Value value) {
    const std::optional<Set> set = interpreter::make_set(
        NodeRef{SvgIdRef{std::string{node}}}, name,
        interpreter::field_value_of(value));
    return set && intents.execute(TreeIntent{*set}).ok();
}

inline std::optional<ir::Value> length_value(std::string_view text) {
    const std::optional<LengthPercentage> value = ir::parse_length(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

inline std::optional<ir::Value> text_value(std::string_view text) {
    return ir::Value{std::string{text}};
}

inline std::optional<ir::Value> paint_value(std::string_view text) {
    const std::optional<Color> value = ir::parse_color(text);
    return value ? std::optional<ir::Value>{Paint{*value}} : std::nullopt;
}

inline std::optional<ir::Value> number_value(std::string_view text) {
    const std::optional<float> value = ir::parse_number(text);
    return value ? std::optional<ir::Value>{static_cast<double>(*value)}
                 : std::nullopt;
}

inline std::optional<ir::Value> transform_value(std::string_view text) {
    if (text == "none") return ir::Value{Transform{}};
    const std::optional<Transform> value = ir::parse_transform(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

}  // namespace svg_editor::plugin_detail
