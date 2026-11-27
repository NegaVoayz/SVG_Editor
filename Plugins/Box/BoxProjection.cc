#include "BoxCommon.hh"

#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace svg_editor::box_plugin {

namespace {

using plugin_detail::child_of;
using plugin_detail::children;
using plugin_detail::failure;
using plugin_detail::group_kind;
using plugin_detail::identity_of;
using plugin_detail::projection_anchor;
using plugin_detail::shape_of;
using plugin_detail::shape_specific;
using plugin_detail::shown;
using plugin_detail::shown_child;

void append_outline_properties(ir::Entity& entity, const NodeView& rect) {
    const Shape::Rect* value = shape_specific<Shape::Rect>(rect);
    if (value == nullptr) return;
    entity.properties.push_back(ir::Property{"x", value->x});
    entity.properties.push_back(ir::Property{"y", value->y});
    entity.properties.push_back(ir::Property{"w", value->w});
    entity.properties.push_back(ir::Property{"h", value->h});
}

void append_outline_fill(ir::Entity& entity, const NodeView& rect) {
    const ElementShape* shape = shape_of(rect);
    if (shape == nullptr || !shape->paint_attr.fill) return;
    entity.properties.push_back(
        ir::Property{"fill", Paint{*shape->paint_attr.fill}});
}

void append_class(ir::Entity& entity, const IdentityAttr& identity) {
    if (identity.class_.empty()) return;
    entity.properties.push_back(ir::Property{"class", identity.class_});
}

void append_opacity(ir::Entity& entity, const PaintAttr& paint) {
    if (!paint.opacity) return;
    entity.properties.push_back(
        ir::Property{"opacity", static_cast<double>(*paint.opacity)});
}

void append_group_properties(ir::Entity& entity, const NodeView& group) {
    const ElementShape* shape = shape_of(group);
    if (shape == nullptr) return;
    append_class(entity, shape->identity_attr);
    append_opacity(entity, shape->paint_attr);
}

void append_box_children(ir::Entity& entity, std::vector<ir::EntityId>& hidden,
                         const ChildrenView& children,
                         interpreter::ReadIntentFlow& flow) {
    if (const std::optional<NodeView> rect =
            shown_child(flow, children, rect_id(entity.id))) {
        hidden.push_back(rect_id(entity.id));
        append_outline_properties(entity, *rect);
        append_outline_fill(entity, *rect);
    }
    if (const std::optional<NodeView> label =
            shown_child(flow, children, label_id(entity.id))) {
        hidden.push_back(label_id(entity.id));
        entity.properties.push_back(ir::Property{"label", label->text});
    }
}

}  // namespace

std::expected<interpreter::ProjectedEntity, ir::Failure> project_box(
    ir::EntityRef anchor, interpreter::ReadIntentFlow& flow) {
    const std::expected<NodeView, ir::Failure> group =
        projection_anchor(flow, anchor, plugin_id, "box");
    if (!group) {
        return std::unexpected(group.error());
    }

    ir::Entity entity;
    entity.id = identity_of(*group);
    entity.type = std::string{box_type};
    entity.display_name = "box";
    entity.transform = group->transform;

    const std::optional<ChildrenView> child_list = children(flow, entity.id);
    if (!child_list) {
        return std::unexpected(
            ir::Failure{std::string{plugin_id}, "projection-children",
                        "the box children could not be read"});
    }
    std::vector<ir::EntityId> hidden;
    append_box_children(entity, hidden, *child_list, flow);
    append_group_properties(entity, *group);
    return interpreter::ProjectedEntity{std::move(entity), std::move(hidden)};
}

std::generator<std::string> brief_box(const ir::Entity& entity,
                                     interpreter::ReadIntentFlow&) {
    co_yield ir::entity_details(entity);
    co_yield "(box)";
}

std::generator<std::string> brief_box_anchor(const ir::Entity& entity,
                                             interpreter::ReadIntentFlow& flow) {
    const std::optional<NodeView> group = shown(flow, entity.id);
    if (!group) co_return;
    const std::optional<std::string> kind = group_kind(*group);
    if (plugin_detail::is_group_kind(kind, "box")) co_yield "(box)";
}

}  // namespace svg_editor::box_plugin
