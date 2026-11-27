#include "Interpreter.hh"

#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "DataKind.hh"
#include "InterpreterHelpers.hh"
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
    const std::optional<Intent> intent = translate_operation(operation);
    if (!intent) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "invalid-operation",
                                  "operation is not a read operation"}};
    }
    if (const auto* children = std::get_if<ir::ShowChildren>(&operation)) {
        return dispatch_children(*children, *intent);
    }
    return from_backend(planner_.dispatch(*intent));
}

Result Interpreter::dispatch_children(const ir::ShowChildren& children,
                                      const Intent& intent) {
    const Outcome outcome = planner_.dispatch(intent);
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

Result Interpreter::dispatch_write_property(
    const ir::WriteProperty& property, FlowSession& flow) {
    const std::optional<Id> node =
        property_node(property.property, flow.allow_hidden());
    if (!node) return missing_entity(property.property.node);
    if (property.property.name == SetModelKind::name) {
        return dispatch_model_kind(property, *node, flow);
    }
    const std::optional<Set> set =
        make_set(NodeRef{HandleRef{*node}}, property.property.name,
                 field_value_of(property.value));
    if (!set) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{
                "", "unknown-attribute",
                "unknown attribute: " +
                    quote_if_needed(property.property.name)}};
    }
    return dispatch_intent(Intent{*set}, flow, true, flow.allow_hidden());
}

Result Interpreter::dispatch_model_kind(const ir::WriteProperty& property,
                                        Id node, FlowSession& flow) {
    const std::string* value = std::get_if<std::string>(&property.value);
    const std::optional<DataKind> kind =
        value == nullptr ? std::nullopt : DataKind::parse(*value);
    if (!kind) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{
                "", "unknown-attribute",
                "unknown attribute: " +
                    quote_if_needed(property.property.name)}};
    }
    return dispatch_intent(
        Intent{SetModelKind{NodeRef{HandleRef{node}}, *kind}}, flow, true,
        flow.allow_hidden());
}

Result Interpreter::dispatch_intent(const Intent& intent, FlowSession& flow,
                                    bool counts_as_write, bool allow_hidden) {
    if (!allow_hidden) {
        if (const std::optional<Result> hidden = hidden_reference(intent)) {
            return *hidden;
        }
    }
    const Outcome outcome = planner_.dispatch_staged(intent);
    if (!outcome.ok() || !counts_as_write || !flow.writable()) {
        return from_backend(outcome);
    }
    invalidate_projection();
    record_write(outcome, flow);
    return from_backend(outcome);
}

std::optional<Result> Interpreter::hidden_reference(const Intent& intent) {
    const auto visibility = projection_index();
    if (!visibility) {
        return Result{visibility.error().kind,
                      ir::Failure{visibility.error()}};
    }
    for (const NodeRef& reference : all_refs(intent)) {
        if (!std::holds_alternative<SvgIdRef>(reference)) continue;
        const std::string& id = std::get<SvgIdRef>(reference).name;
        const auto entry = (*visibility)->by_id.find(id);
        if (entry != (*visibility)->by_id.end() &&
            (*visibility)->nodes[entry->second].hidden) {
            return missing_entity(id);
        }
    }
    return std::nullopt;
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
