#include "Interpreter.hh"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "InterpreterHelpers.hh"
#include "OperationExecution.hh"
#include "Visitor.hh"

namespace svg_editor::interpreter {

using namespace support;

namespace {

Result missing_entity(std::string_view id) {
    return Result{
        ir::ResultKind::Unknown,
        ir::Failure{"", "missing-entity",
                    "no such shape: " + quote_if_needed(id)}};
}

}  // namespace

std::optional<Id> Interpreter::property_node(
    const ir::PropertyRef& property, bool allow_hidden) {
    if (allow_hidden) return direct_node(property.node);
    const auto index = projection_index();
    if (!index) return std::nullopt;
    return visible_node(**index, ir::EntityRef::named(property.node));
}

Result Interpreter::dispatch_read_property(const ir::PropertyRef& property) {
    const auto index = projection_index();
    if (!index) {
        return Result{index.error().kind, ir::Failure{index.error()}};
    }
    const std::optional<Id> node =
        visible_node(**index, ir::EntityRef::named(property.node));
    if (!node) return missing_entity(property.node);
    return Result{ir::ResultKind::View,
                  ir::View{ir::PropertyView{
                      property, standard_property(*node, property.name)}}};
}

Result Interpreter::execute_read(const ir::Operation& operation) {
    FlowSession flow{*this, false};
    if (const auto* show = std::get_if<ir::Show>(&operation)) {
        return dispatch_show(*show, flow);
    }
    if (const auto* brief = std::get_if<ir::Brief>(&operation)) {
        return dispatch_brief(*brief, flow);
    }
    if (const auto* property = std::get_if<ir::ReadProperty>(&operation)) {
        return dispatch_read_property(property->property);
    }
    if (const auto* children = std::get_if<ir::ShowChildren>(&operation)) {
        return dispatch_children(*children, flow);
    }
    auto submit = [this](const auto& intent) {
        return from_backend(planner_.dispatch(intent));
    };
    return detail::execute_operation(operation, submit);
}

Result Interpreter::dispatch_children(const ir::ShowChildren& children,
                                      FlowSession&) {
    const std::optional<NodeRef> reference = backend_ref(children.node);
    if (!reference) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "invalid-operation",
                                  "show children has no target"}};
    }
    const Outcome outcome = planner_.dispatch(ShowChildren{*reference});
    if (!outcome.ok()) return from_backend(outcome);
    const Id parent = std::get<ChildrenView>(outcome.view()).parent;
    if (children.raw) {
        return Result{ir::ResultKind::View,
                      ir::View{project_raw_children(parent)}};
    }
    const auto projected = project_children(parent);
    if (!projected) {
        return Result{projected.error().kind,
                      ir::Failure{projected.error()}};
    }
    return Result{ir::ResultKind::View, ir::View{*projected}};
}

CommandResult Interpreter::invoke_command(UserCommandHandler handler,
                                          ParsedCommandView command) {
    return std::visit(
        detail::Overload{
            [this, command](UserReadFn callback) {
                return invoke_read_command(callback, command);
            },
            [this, command](UserOneShotFn callback) {
                return invoke_one_shot_command(callback, command);
            },
            [this, command](UserWriteFn callback) {
                return invoke_write_command(callback, command);
            },
        },
        handler);
}

bool Interpreter::has_operation_handler(ir::TypeId type,
                                        ir::OperationKind kind) const {
    const auto found = handlers_by_type_.find(type);
    return found != handlers_by_type_.end() &&
           found->second.operations.contains(kind);
}

Result Interpreter::dispatch_primitive_property(
    const ir::PropertyRef& property, FlowSession& flow) {
    const std::optional<Id> node =
        property_node(property, flow.allow_hidden());
    if (!node) return missing_entity(property.node);
    return Result{ir::ResultKind::View,
                  ir::View{ir::PropertyView{
                      property, standard_property(*node, property.name)}}};
}

void Interpreter::record_write(const Outcome& outcome, FlowSession& flow) {
    flow.writes += 1;
    const auto* event = std::get_if<Event>(&outcome.result);
    if (event == nullptr) return;
    const std::optional<event::EditEvent> edit = edit_event_of(*event);
    if (!edit) return;
    if (flow.writes == 1) flow.only_event = *edit;
    else flow.only_event.reset();
}

}  // namespace svg_editor::interpreter
