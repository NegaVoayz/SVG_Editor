#include "Interpreter.hh"

#include <optional>
#include <utility>
#include <variant>

#include "InterpreterHelpers.hh"

namespace svg_editor::interpreter {

using namespace support;

Result Interpreter::ReadSession::execute(const ir::Operation& operation) {
    if (ir::operation_access(operation) != ir::Access::Read) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "write-in-read-flow",
                                  "a read-only command cannot write the document"}};
    }
    return interpreter_.execute_read(operation);
}

Result Interpreter::FlowSession::execute(const ir::Operation& operation) {
    if (failure_) return *failure_;
    if (depth >= 256) {
        failure_ = Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "flow-recursion",
                        "transaction flow exceeded its nesting limit"}};
        return *failure_;
    }
    if (!writable_ && ir::operation_access(operation) != ir::Access::Read) {
        failure_ = Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "write-in-read-flow",
                        "a read-only flow cannot write the document"}};
        return *failure_;
    }
    ++depth;
    Result result = interpreter_.dispatch_in_transaction(operation, *this);
    --depth;
    if (!result.ok()) failure_ = result;
    return result;
}

Outcome Interpreter::ProjectorFlow::execute(const ReadIntent& intent) {
    return std::visit(
        [this](const auto& value) {
            return interpreter_.planner_.dispatch(Intent{value});
        },
        intent);
}

Outcome Interpreter::IntentSession::execute(const ReadIntent& intent) {
    return std::visit(
        [this](const auto& value) {
            return interpreter_.planner_.dispatch(Intent{value});
        },
        intent);
}

Outcome Interpreter::IntentSession::execute(const TreeIntent& intent) {
    Outcome outcome = std::visit(
        [this](const auto& value) {
            return interpreter_.planner_.dispatch_staged(Intent{value});
        },
        intent);
    if (!outcome.ok()) {
        has_failure_ = true;
        failure_ = interpreter_.from_backend(outcome);
        return outcome;
    }

    interpreter_.invalidate_projection();
    last_result_ = interpreter_.from_backend(outcome);
    flow_.writes += 1;
    if (flow_.writes != 1) {
        flow_.only_event.reset();
        return outcome;
    }
    flow_.only_event.reset();
    const auto* edit = std::get_if<Event>(&outcome.result);
    if (edit == nullptr) return outcome;
    std::optional<event::EditEvent> event = edit_event_of(*edit);
    if (event) flow_.only_event = std::move(*event);
    return outcome;
}

Result Interpreter::dispatch_read_property(const ir::PropertyRef& property) {
    const auto index = projection_index();
    if (!index) {
        return Result{index.error().kind, ir::Failure{index.error()}};
    }
    const std::optional<Id> node =
        visible_node(**index, ir::EntityRef::named(property.node));
    if (!node) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "missing-entity",
                        "no such shape: " + quote_if_needed(property.node)}};
    }
    return Result{ir::ResultKind::View,
                  ir::View{ir::PropertyView{
                      property, standard_property(*node, property.name)}}};
}

}  // namespace svg_editor::interpreter
