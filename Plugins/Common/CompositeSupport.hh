#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Brief.hh"
#include "InterpreterApi.hh"
#include "OperationValues.hh"

namespace svg_editor::plugin_detail {

template<typename Flow>
std::optional<NodeView> shown(Flow& flow, std::string_view id) {
    const Outcome outcome =
        flow.execute(Show{NodeRef{SvgIdRef{std::string{id}}}});
    if (!outcome.ok()) return std::nullopt;
    const auto* node = std::get_if<NodeView>(&outcome.view());
    return node == nullptr ? std::nullopt : std::optional<NodeView>{*node};
}

template<typename Flow>
std::expected<NodeView, ir::Failure> projection_anchor(
    Flow& flow, const ir::EntityRef& anchor, std::string_view plugin,
    std::string_view type) {
    if (anchor.is_root()) {
        return std::unexpected(
            ir::Failure{std::string{plugin}, "projection-anchor",
                        "a " + std::string{type} + " needs a named anchor"});
    }
    const std::optional<NodeView> group = shown(flow, anchor.id);
    if (!group) {
        return std::unexpected(
            ir::Failure{std::string{plugin}, "projection-anchor",
                        "the " + std::string{type} +
                            " anchor could not be read"});
    }
    return *group;
}

template<typename Flow>
std::optional<ChildrenView> children(Flow& flow, std::string_view id) {
    const Outcome outcome =
        flow.execute(ShowChildren{NodeRef{SvgIdRef{std::string{id}}}});
    if (!outcome.ok()) return std::nullopt;
    const auto* view = std::get_if<ChildrenView>(&outcome.view());
    if (view == nullptr) return std::nullopt;
    return *view;
}

inline bool child_named(const ChildView& child, std::string_view id) {
    const auto* shape = std::get_if<ElementShape>(&child.shape);
    return shape != nullptr && shape->identity_attr.id == id;
}

template<typename Flow>
std::optional<NodeView> shown_child(Flow& flow, const ChildrenView& children,
                                    std::string_view id) {
    if (std::ranges::none_of(children.children,
                             [id](const ChildView& child) {
                                 return child_named(child, id);
                             })) {
        return std::nullopt;
    }
    return shown(flow, id);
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

inline const Shape* geometry_of(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    return shape == nullptr ? nullptr : std::get_if<Shape>(&shape->data);
}

template<typename Specific>
inline const Specific* shape_specific(const NodeView& node) {
    const Shape* geometry = geometry_of(node);
    return geometry == nullptr ? nullptr
                               : std::get_if<Specific>(&geometry->specific);
}

inline const Container::Group* group_of(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    if (shape == nullptr) return nullptr;
    const auto* container = std::get_if<ContainerShape>(&shape->data);
    if (container == nullptr) return nullptr;
    return std::get_if<Container::Group>(&container->specific);
}

inline std::optional<std::string> group_kind(const NodeView& node) {
    const Container::Group* group = group_of(node);
    return group == nullptr ? std::nullopt
                            : std::optional<std::string>{group->data_kind};
}

inline bool is_group_kind(const std::optional<std::string>& kind,
                          std::string_view expected) {
    return kind && *kind == expected;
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

template<edit_field::FieldLike Field>
bool write_field(interpreter::IntentFlow& intents, NodeRef node,
                 typename Field::value_type value) {
    return intents.execute(Set<Field>{std::move(node), std::move(value)}).ok();
}

}  // namespace svg_editor::plugin_detail
