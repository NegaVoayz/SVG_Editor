#include "MatchCommon.hh"

#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace svg_editor::match_plugin {

namespace {

using plugin_detail::child_of;
using plugin_detail::children;
using plugin_detail::group_kind;
using plugin_detail::identity_of;
using plugin_detail::projection_anchor;
using plugin_detail::shape_of;
using plugin_detail::shown;
using plugin_detail::shown_child;

void append_group_properties(ir::Entity& entity, const NodeView& group) {
    const ElementShape* shape = shape_of(group);
    if (shape == nullptr) return;
    if (!shape->identity_attr.class_.empty()) {
        entity.properties.push_back(
            ir::Property{"class", shape->identity_attr.class_});
    }
    if (shape->paint_attr.opacity) {
        entity.properties.push_back(
            ir::Property{"opacity",
                         static_cast<double>(*shape->paint_attr.opacity)});
    }
}

void append_head(ir::Entity& entity, const NodeView& head) {
    const ElementShape* shape = shape_of(head);
    if (shape == nullptr) return;
    const auto* geometry = std::get_if<Shape>(&shape->data);
    if (geometry == nullptr) return;
    const auto* circle = std::get_if<Shape::Circle>(&geometry->specific);
    if (circle != nullptr) {
        entity.properties.push_back(ir::Property{"head-radius", circle->r});
    }
}

void append_body(ir::Entity& entity, const NodeView& body) {
    const ElementShape* shape = shape_of(body);
    if (shape == nullptr) return;
    const auto* geometry = std::get_if<Shape>(&shape->data);
    if (geometry == nullptr) return;
    const auto* rect = std::get_if<Shape::Rect>(&geometry->specific);
    if (rect != nullptr) {
        entity.properties.push_back(ir::Property{"body-length", rect->h});
    }
}

void append_match_children(ir::Entity& entity, std::vector<ir::EntityId>& hidden,
                           const ChildrenView& children,
                           interpreter::ReadIntentFlow& flow) {
    if (const std::optional<NodeView> head =
            shown_child(flow, children, head_id(entity.id))) {
        hidden.push_back(head_id(entity.id));
        append_head(entity, *head);
    }
    if (const std::optional<NodeView> body =
            shown_child(flow, children, body_id(entity.id))) {
        hidden.push_back(body_id(entity.id));
        append_body(entity, *body);
    }
}

}  // namespace

std::expected<interpreter::ProjectedEntity, ir::Failure> project_match(
    ir::EntityRef anchor, interpreter::ReadIntentFlow& flow) {
    const std::expected<NodeView, ir::Failure> group =
        projection_anchor(flow, anchor, plugin_id, "match");
    if (!group) {
        return std::unexpected(group.error());
    }
    ir::Entity entity;
    entity.id = identity_of(*group);
    entity.type = std::string{match_type};
    entity.display_name = "match";
    entity.transform = group->transform;

    const std::optional<ChildrenView> child_list = children(flow, entity.id);
    if (!child_list) {
        return std::unexpected(
            ir::Failure{std::string{plugin_id}, "projection-children",
                        "the match children could not be read"});
    }
    std::vector<ir::EntityId> hidden;
    append_match_children(entity, hidden, *child_list, flow);
    append_group_properties(entity, *group);
    return interpreter::ProjectedEntity{std::move(entity), std::move(hidden)};
}

std::generator<std::string> brief_match(const ir::Entity& entity,
                                       interpreter::ReadIntentFlow&) {
    co_yield ir::entity_details(entity);
    co_yield "(match)";
}

std::generator<std::string> brief_match_anchor(const ir::Entity& entity,
                                               interpreter::ReadIntentFlow& flow) {
    const std::optional<NodeView> group = shown(flow, entity.id);
    if (!group) co_return;
    const std::optional<std::string> kind = group_kind(*group);
    if (kind && *kind == "match") co_yield "(match)";
}

}  // namespace svg_editor::match_plugin
