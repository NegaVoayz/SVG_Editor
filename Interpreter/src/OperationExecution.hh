#pragma once

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Intent.hh"
#include "Operation.hh"

namespace svg_editor::interpreter::detail {

inline std::optional<NodeRef> backend_ref(const ir::EntityRef& reference) {
    if (reference.is_root()) return NodeRef{RootRef{}};
    if (reference.id.empty()) return std::nullopt;
    return NodeRef{SvgIdRef{reference.id}};
}

inline EditTarget edit_target(ir::EditTarget target) {
    static constexpr std::array<EditTarget, 3> targets{
        EditTarget::Default, EditTarget::Transform, EditTarget::Params};
    return targets[static_cast<std::size_t>(target)];
}

inline EditScope edit_scope(ir::EditScope scope) {
    static constexpr std::array<EditScope, 3> scopes{
        EditScope::Default, EditScope::Cascade, EditScope::Restrict};
    return scopes[static_cast<std::size_t>(scope)];
}

inline ir::Result invalid_operation() {
    return ir::Result{
        ir::ResultKind::Unknown,
        ir::Failure{"", "invalid-operation",
                    "operation could not be translated to backend work"}};
}

template<typename Sink>
ir::Result submit_named(ir::EntityRef reference, Sink& sink, auto build) {
    const std::optional<NodeRef> node = backend_ref(reference);
    if (!node) return invalid_operation();
    return sink(build(*node));
}

template<typename Sink>
struct OperationDispatcher {
    Sink& sink;

    ir::Result operator()(const ir::CreateNode&) const {
        return invalid_operation();
    }
    ir::Result operator()(const ir::Delete& value) const {
        return submit_named(value.node, sink,
                            [](const NodeRef& node) { return Delete{node}; });
    }
    ir::Result operator()(const ir::Move& value) const {
        return submit_named(
            value.node, sink, [&value](const NodeRef& node) {
                return Move{node, value.dx, value.dy,
                            edit_target(value.target),
                            edit_scope(value.scope)};
            });
    }
    ir::Result operator()(const ir::ScaleBy& value) const {
        return submit_named(
            value.node, sink, [&value](const NodeRef& node) {
                return ScaleBy{node, value.factor,
                               edit_target(value.target),
                               edit_scope(value.scope)};
            });
    }
    ir::Result operator()(const ir::Group& value) const {
        std::vector<NodeRef> nodes;
        nodes.reserve(value.nodes.size());
        for (const ir::EntityRef& node : value.nodes) {
            const std::optional<NodeRef> mapped = backend_ref(node);
            if (!mapped) return invalid_operation();
            nodes.push_back(*mapped);
        }
        return sink(Group{value.id, std::move(nodes)});
    }
    ir::Result operator()(const ir::Ungroup& value) const {
        return submit_named(
            value.node, sink, [](const NodeRef& node) { return Ungroup{node}; });
    }
    ir::Result operator()(const ir::AddTo& value) const {
        const std::optional<NodeRef> parent = backend_ref(value.parent);
        const std::optional<NodeRef> node = backend_ref(value.node);
        if (!parent || !node) return invalid_operation();
        return sink(AddTo{*parent, *node});
    }
    ir::Result operator()(const ir::Front& value) const {
        return submit_named(
            value.node, sink, [](const NodeRef& node) { return Front{node}; });
    }
    ir::Result operator()(const ir::Back& value) const {
        return submit_named(
            value.node, sink, [](const NodeRef& node) { return Back{node}; });
    }
    ir::Result operator()(const ir::SetProperty&) const {
        return invalid_operation();
    }
    ir::Result operator()(const ir::ReadProperty&) const {
        return invalid_operation();
    }
    ir::Result operator()(const ir::Undo&) const { return sink(Undo{}); }
    ir::Result operator()(const ir::Redo&) const { return sink(Redo{}); }
    ir::Result operator()(const ir::Checkout& value) const {
        return sink(Checkout{value.commit, value.limit});
    }
    ir::Result operator()(const ir::SetCanvas& value) const {
        return sink(SetCanvas{value.width, value.height});
    }
    ir::Result operator()(const ir::Init& value) const {
        return sink(Init{value.width, value.height});
    }
    ir::Result operator()(const ir::Show& value) const {
        return submit_named(
            value.node, sink, [](const NodeRef& node) { return Show{node}; });
    }
    ir::Result operator()(const ir::ShowChildren& value) const {
        return submit_named(
            value.node, sink,
            [](const NodeRef& node) { return ShowChildren{node}; });
    }
    ir::Result operator()(const ir::ShowHistory& value) const {
        return sink(ShowHistory{value.limit});
    }
    ir::Result operator()(const ir::Read& value) const {
        return sink(Read{value.path});
    }
    ir::Result operator()(const ir::Save& value) const {
        return sink(Save{value.path});
    }
    ir::Result operator()(const ir::HasChanged& value) const {
        return submit_named(
            value.node, sink,
            [](const NodeRef& node) { return HasChanged{node}; });
    }
    ir::Result operator()(const ir::Brief&) const {
        return invalid_operation();
    }
    ir::Result operator()(const ir::ListDirectory&) const {
        return sink(ListDirectory{});
    }
};

template<typename Sink>
ir::Result execute_operation(const ir::Operation& operation, Sink& sink) {
    return std::visit(OperationDispatcher<Sink>{sink}, operation);
}

}  // namespace svg_editor::interpreter::detail
