#include "Interpreter.hh"

#include <algorithm>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "Brief.hh"
#include "DataKind.hh"
#include "IrValidation.hh"
#include "InterpreterHelpers.hh"

namespace svg_editor::interpreter {

using namespace support;

std::expected<ProjectedEntity, ir::Failure> Interpreter::project_entity(
    Id node, const Node& payload, const ir::Entity& standard,
    ProjectorFlow& session) {
    if (!std::holds_alternative<SVGNode>(payload) ||
        !std::holds_alternative<Container>(
            std::get<SVGNode>(payload).data)) {
        return ProjectedEntity{standard, {}};
    }
    const Container& container =
        std::get<Container>(std::get<SVGNode>(payload).data);
    if (!std::holds_alternative<Container::Group>(container.specific)) {
        return ProjectedEntity{standard, {}};
    }
    const std::string& data_kind =
        std::get<Container::Group>(container.specific).data_kind;
    if (data_kind.empty()) return ProjectedEntity{standard, {}};
    const std::optional<DataKind> kind = DataKind::parse(data_kind);
    if (!kind) {
        return std::unexpected(ir::Failure{
            "", "data-kind",
            "the stored data-kind '" + data_kind + "' is not valid"});
    }
    const auto located = projection_by_selector_.find(
        ProjectionSelector{*kind});
    if (located == projection_by_selector_.end()) {
        return ProjectedEntity{standard, {}};
    }
    const DataRegistration& registration = data_[located->second];
    if (registration.project == nullptr) {
        return std::unexpected(ir::Failure{
            registration.plugin_id, "projection-registration",
            "the selected projection has no implementation"});
    }

    std::expected<ProjectedEntity, ir::Failure> projected =
        std::unexpected(ir::Failure{
            registration.plugin_id, "projection-exception",
            "projection failed"});
    try {
        projected =
            registration.project(ir::EntityRef::named(standard.id), session);
    } catch (const std::exception& error) {
        return std::unexpected(ir::Failure{
            registration.plugin_id, "projection-exception", error.what()});
    } catch (...) {
        return std::unexpected(ir::Failure{
            registration.plugin_id, "projection-exception",
            "projection failed"});
    }
    if (!projected) return projected;
    if (projected->entity.id != standard.id) {
        return std::unexpected(ir::Failure{
            registration.plugin_id, "projection-id",
            "projected entity '" + projected->entity.id +
                "' does not match anchor '" + standard.id + "'"});
    }
    if (const auto problem =
            ir::validate_entity(registration.descriptor, projected->entity)) {
        return std::unexpected(
            ir::Failure{registration.plugin_id, "projection-schema", *problem});
    }
    std::unordered_set<Id> hidden;
    hidden.reserve(projected->hidden.size());
    for (const ir::EntityId& id : projected->hidden) {
        const std::optional<Id> child = direct_node(id);
        if (!child || planner_.parent(*child) != node) {
            return std::unexpected(ir::Failure{
                registration.plugin_id, "projection-hidden",
                "owned child '" + id +
                    "' is not a direct child of the anchor"});
        }
        hidden.insert(*child);
    }
    return projected;
}

std::generator<std::string> Interpreter::brief_fragments(
    const ir::Entity& entity) {
    co_yield ir::entity_name(entity);
    ProjectorFlow session{*this};
    for (const BriefRegistration& registration : briefs_) {
        if ((!registration.type_id.empty() &&
             registration.type_id != entity.type) ||
            registration.generate == nullptr) {
            continue;
        }
        try {
            for (std::string fragment :
                 registration.generate(entity, session)) {
                co_yield std::move(fragment);
            }
        } catch (...) {
        }
    }
}

std::expected<std::string, ir::Failure> Interpreter::project_brief(
    Id node, bool raw) {
    ir::Entity entity;
    if (raw) {
        entity = standard_projection(node);
    } else {
        const auto index = projection_index();
        if (!index) return std::unexpected(index.error());
        const auto located = (*index)->by_node.find(node);
        if (located == (*index)->by_node.end()) {
            return std::unexpected(ir::Failure{
                "", "projection-node",
                "the node is absent from the projection"});
        }
        entity = (*index)->nodes[located->second].entity;
    }
    std::string text;
    for (std::string fragment : brief_fragments(entity)) {
        const std::size_t first = fragment.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        const std::size_t last = fragment.find_last_not_of(" \t\r\n");
        fragment = fragment.substr(first, last - first + 1);
        if (!text.empty()) text.push_back(' ');
        text += fragment;
    }
    return text;
}

std::expected<std::optional<ir::Entity>, ir::Failure> Interpreter::entity_for(
    Id node) {
    const auto index = projection_index();
    if (!index) return std::unexpected(index.error());
    const auto located = (*index)->by_node.find(node);
    if (located == (*index)->by_node.end()) return std::nullopt;
    return std::optional<ir::Entity>{(*index)->nodes[located->second].entity};
}

std::expected<const Interpreter::ProjectionIndex*, ir::Failure>
Interpreter::projection_index() {
    if (projection_cache_) return &*projection_cache_;
    std::expected<ProjectionIndex, ir::Failure> built = build_index();
    if (!built) return std::unexpected(built.error());
    projection_cache_ = std::move(*built);
    return &*projection_cache_;
}

std::expected<Interpreter::ProjectionIndex, ir::Failure>
Interpreter::build_index() {
    ProjectionIndex index;
    ProjectorFlow session{*this};
    struct Pending {
        Id node;
        bool hidden;
    };
    std::vector<Pending> stack;
    if (planner_.has_document()) {
        stack.push_back(Pending{planner_.root(), false});
    }
    while (!stack.empty()) {
        const Pending pending = stack.back();
        stack.pop_back();
        const Id node = pending.node;
        const std::optional<Node> payload = planner_.node(node);
        if (!payload || !std::holds_alternative<SVGNode>(*payload)) continue;
        ir::Entity entity = standard_projection(node, *payload);
        auto projected = project_entity(node, *payload, entity, session);
        if (!projected) return std::unexpected(projected.error());
        entity = std::move(projected->entity);

        std::unordered_set<Id> hidden;
        hidden.reserve(projected->hidden.size());
        for (const ir::EntityId& id : projected->hidden) {
            const std::optional<Id> child = direct_node(id);
            if (!child) {
                return std::unexpected(ir::Failure{
                    "", "projection-hidden",
                    "owned child '" + id +
                        "' disappeared during projection"});
            }
            hidden.insert(*child);
        }
        const std::size_t position = index.nodes.size();
        index.nodes.push_back(
            IndexedEntity{node, std::move(entity), pending.hidden});
        index.by_node.emplace(node, position);
        index.by_id.emplace(index.nodes.back().entity.id, position);
        for (const Id child : backend_children(node)) {
            stack.push_back(
                Pending{child, pending.hidden || hidden.contains(child)});
        }
    }
    return index;
}

std::optional<ir::Entity> Interpreter::parent_entity(
    const ProjectionIndex& index, Id node) {
    const std::optional<Id> parent = planner_.parent(node);
    if (!parent) return std::nullopt;
    const auto entry = index.by_node.find(*parent);
    if (entry == index.by_node.end() ||
        index.nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return index.nodes[entry->second].entity;
}

std::expected<ir::NodeView, ir::Failure> Interpreter::project_show(Id node) {
    const auto index = projection_index();
    if (!index) return std::unexpected(index.error());
    const auto located = (*index)->by_node.find(node);
    if (located == (*index)->by_node.end()) {
        return std::unexpected(ir::Failure{
            "", "projection-node", "the node is absent from the projection"});
    }
    ir::NodeView view;
    view.entity = (*index)->nodes[located->second].entity;
    view.parent = parent_entity(**index, node);
    return view;
}

ir::NodeView Interpreter::project_raw_show(Id node) {
    ir::NodeView view;
    view.entity = standard_projection(node);
    if (const std::optional<Id> parent = planner_.parent(node)) {
        view.parent = standard_projection(*parent);
    }
    return view;
}

std::expected<ir::ChildrenView, ir::Failure> Interpreter::project_children(
    Id node) {
    const auto index = projection_index();
    if (!index) return std::unexpected(index.error());
    const auto parent = (*index)->by_node.find(node);
    if (parent == (*index)->by_node.end()) {
        return std::unexpected(ir::Failure{
            "", "projection-node",
            "the parent is absent from the projection"});
    }
    ir::ChildrenView view;
    view.parent = (*index)->nodes[parent->second].entity;
    for (const Id child : backend_children(node)) {
        const auto entry = (*index)->by_node.find(child);
        if (entry != (*index)->by_node.end() &&
            !(*index)->nodes[entry->second].hidden) {
            view.children.push_back((*index)->nodes[entry->second].entity);
        }
    }
    return view;
}

ir::ChildrenView Interpreter::project_raw_children(Id node) {
    ir::ChildrenView view;
    view.parent = standard_projection(node);
    for (const Id child : backend_children(node)) {
        const std::optional<Node> payload = planner_.node(child);
        if (payload && std::holds_alternative<SVGNode>(*payload)) {
            view.children.push_back(standard_projection(child, *payload));
        }
    }
    return view;
}

std::optional<Id> Interpreter::visible_node(
    const ProjectionIndex& index, const ir::EntityRef& reference) {
    if (reference.is_root()) {
        return planner_.has_document()
                   ? std::optional<Id>{planner_.root()}
                   : std::nullopt;
    }
    if (reference.id == "svg" && planner_.has_document()) {
        return planner_.root();
    }
    const auto entry = index.by_id.find(reference.id);
    if (entry == index.by_id.end() ||
        index.nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return index.nodes[entry->second].node;
}

}  // namespace svg_editor::interpreter
