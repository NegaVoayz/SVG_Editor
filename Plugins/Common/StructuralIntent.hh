#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Intent.hh"
#include "Operation.hh"

namespace svg_editor::plugin_detail {

inline NodeRef backend_ref(const ir::EntityRef& reference) {
    if (reference.is_root()) return NodeRef{RootRef{}};
    return NodeRef{SvgIdRef{reference.id}};
}

inline EditTarget backend_target(ir::EditTarget target) {
    static constexpr std::array<EditTarget, 3> targets{
        EditTarget::Default, EditTarget::Transform, EditTarget::Params};
    return targets[static_cast<std::size_t>(target)];
}

inline EditScope backend_scope(ir::EditScope scope) {
    static constexpr std::array<EditScope, 3> scopes{
        EditScope::Default, EditScope::Cascade, EditScope::Restrict};
    return scopes[static_cast<std::size_t>(scope)];
}

struct StructuralIntentVisitor {
    std::optional<TreeIntent> operator()(const ir::Move& value) const {
        return TreeIntent{Move{
            backend_ref(value.node), value.dx, value.dy,
            backend_target(value.target), backend_scope(value.scope)}};
    }
    std::optional<TreeIntent> operator()(const ir::ScaleBy& value) const {
        return TreeIntent{ScaleBy{
            backend_ref(value.node), value.factor,
            backend_target(value.target), backend_scope(value.scope)}};
    }
    std::optional<TreeIntent> operator()(const ir::Delete& value) const {
        return TreeIntent{Delete{backend_ref(value.node)}};
    }
    std::optional<TreeIntent> operator()(const ir::Group& value) const {
        std::vector<NodeRef> nodes;
        nodes.reserve(value.nodes.size());
        for (const ir::EntityRef& node : value.nodes) {
            nodes.push_back(backend_ref(node));
        }
        return TreeIntent{Group{value.id, std::move(nodes)}};
    }
    std::optional<TreeIntent> operator()(const ir::Ungroup& value) const {
        return TreeIntent{Ungroup{backend_ref(value.node)}};
    }
    std::optional<TreeIntent> operator()(const ir::Front& value) const {
        return TreeIntent{Front{backend_ref(value.node)}};
    }
    std::optional<TreeIntent> operator()(const ir::Back& value) const {
        return TreeIntent{Back{backend_ref(value.node)}};
    }
    std::optional<TreeIntent> operator()(const ir::AddTo& value) const {
        return TreeIntent{AddTo{backend_ref(value.parent),
                                backend_ref(value.node)}};
    }
    std::optional<TreeIntent> operator()(const ir::SetProperty&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::CreateNode&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::ReadProperty&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::WriteProperty&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Undo&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Redo&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Checkout&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::SetCanvas&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Init&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Show&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::ShowChildren&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::ShowHistory&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Read&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Save&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::HasChanged&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::Brief&) const {
        return std::nullopt;
    }
    std::optional<TreeIntent> operator()(const ir::ListDirectory&) const {
        return std::nullopt;
    }
};

inline std::optional<TreeIntent> structural_intent(
    const ir::Operation& operation) {
    return std::visit(StructuralIntentVisitor{}, operation);
}

struct StructuralSummaryVisitor {
    std::string_view plugin;
    std::string_view id;

    std::optional<std::string> operator()(const ir::Move& value) const {
        return std::string{plugin} + "#" + std::string{id} + " moved by (" +
               to_text(value.dx) + ", " + to_text(value.dy) + ")";
    }
    std::optional<std::string> operator()(const ir::ScaleBy& value) const {
        return std::string{plugin} + "#" + std::string{id} + " scaled by " +
               number_text(value.factor);
    }
    std::optional<std::string> operator()(const ir::Delete&) const {
        return std::string{plugin} + "#" + std::string{id} + " deleted";
    }
    std::optional<std::string> operator()(const ir::Front&) const {
        return std::string{plugin} + "#" + std::string{id} +
               " moved to the front";
    }
    std::optional<std::string> operator()(const ir::Back&) const {
        return std::string{plugin} + "#" + std::string{id} +
               " moved to the back";
    }
    std::optional<std::string> operator()(const ir::AddTo& value) const {
        return value.node.id + " added to " + std::string{plugin} + "#" +
               std::string{id};
    }
    std::optional<std::string> operator()(const ir::Group&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Ungroup&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::CreateNode&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::SetProperty&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::ReadProperty&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::WriteProperty&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Undo&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Redo&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Checkout&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::SetCanvas&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Init&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Show&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::ShowChildren&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::ShowHistory&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Read&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Save&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::HasChanged&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::Brief&) const {
        return std::nullopt;
    }
    std::optional<std::string> operator()(const ir::ListDirectory&) const {
        return std::nullopt;
    }
};

inline std::optional<std::string> structural_summary(
    const ir::Operation& operation, std::string_view plugin,
    std::string_view id) {
    return std::visit(StructuralSummaryVisitor{plugin, id}, operation);
}

}  // namespace svg_editor::plugin_detail
