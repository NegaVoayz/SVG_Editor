#include "BoxCommon.hh"

#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace svg_editor::box_plugin {

namespace {

using plugin_detail::child_of;
using plugin_detail::failure;
using plugin_detail::group_kind;
using plugin_detail::identity_of;
using plugin_detail::shape_of;
using plugin_detail::shown;

void append_outline_properties(ir::Entity& entity, const NodeView& rect) {
    const ElementShape* shape = shape_of(rect);
    if (shape == nullptr) return;
    const auto* geometry = std::get_if<Shape>(&shape->data);
    if (geometry == nullptr) return;
    const auto* value = std::get_if<Shape::Rect>(&geometry->specific);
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

}  // namespace

std::expected<interpreter::ProjectedEntity, ir::Failure> project_box(
    ir::EntityRef anchor, interpreter::ReadIntentFlow& flow) {
    if (anchor.is_root()) {
        return std::unexpected(
            ir::Failure{std::string{plugin_id}, "projection-anchor",
                        "a box needs a named anchor"});
    }
    const std::optional<NodeView> group = shown(flow, anchor.id);
    if (!group) {
        return std::unexpected(
            ir::Failure{std::string{plugin_id}, "projection-anchor",
                        "the box anchor could not be read"});
    }

    ir::Entity entity;
    entity.id = identity_of(*group);
    entity.type = std::string{box_type};
    entity.display_name = "box";
    entity.transform = group->transform;

    std::vector<ir::EntityId> hidden;
    if (const std::optional<NodeView> rect = shown(flow, rect_id(entity.id));
        rect && child_of(*rect, entity.id)) {
        hidden.push_back(rect_id(entity.id));
        append_outline_properties(entity, *rect);
        append_outline_fill(entity, *rect);
    }
    if (const std::optional<NodeView> label = shown(flow, label_id(entity.id));
        label && child_of(*label, entity.id)) {
        hidden.push_back(label_id(entity.id));
        entity.properties.push_back(ir::Property{"label", label->text});
    }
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
    if (kind && *kind == "box") co_yield "(box)";
}

}  // namespace svg_editor::box_plugin
