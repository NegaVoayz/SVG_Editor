#include "Interpreter.hh"

#include <exception>
#include <optional>
#include <string>
#include <variant>

#include "InterpreterHelpers.hh"

namespace svg_editor::interpreter {

using namespace support;

std::optional<Intent> Interpreter::translate_operation(
    const ir::Operation& operation) {
    return detail::translate_operation(operation);
}

Result Interpreter::dispatch(const ir::Operation& operation) {
    if (ir::operation_level(operation) == ir::Level::File ||
        std::holds_alternative<ir::Undo>(operation) ||
        std::holds_alternative<ir::Redo>(operation) ||
        std::holds_alternative<ir::Checkout>(operation)) {
        return dispatch_context(operation);
    }
    if (planner_.transaction_open()) {
        FlowSession flow{*this,
                         ir::operation_access(operation) != ir::Access::Read};
        return dispatch_in_transaction(operation, flow);
    }
    if (ir::operation_access(operation) == ir::Access::Read) {
        return execute_read(operation);
    }
    if (!planner_.has_document()) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "no-document",
                                  "no document. use 'init' or 'read' first"}};
    }
    return dispatch_root_transaction(operation);
}

Result Interpreter::query(const ir::Operation& operation) {
    if (ir::operation_access(operation) != ir::Access::Read) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "not-a-query", "the operation writes the document"}};
    }
    return dispatch(operation);
}

Result Interpreter::dispatch_in_transaction(const ir::Operation& operation,
                                            FlowSession& flow) {
    flow.steps += 1;
    if (ir::operation_level(operation) == ir::Level::File) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "nested-file-operation",
                        "file operations cannot run inside a tree transaction"}};
    }
    if (std::holds_alternative<ir::Undo>(operation) ||
        std::holds_alternative<ir::Redo>(operation) ||
        std::holds_alternative<ir::Checkout>(operation)) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{
                "", "nested-history-operation",
                "history operations cannot run inside a tree transaction"}};
    }
    const ir::OperationKind kind = ir::operation_kind(operation);
    if (kind == ir::OperationKind::ShowNode ||
        kind == ir::OperationKind::HasChanged ||
        kind == ir::OperationKind::Brief ||
        kind == ir::OperationKind::ReadProperty ||
        kind == ir::OperationKind::WriteProperty ||
        kind == ir::OperationKind::CreateNode) {
        return dispatch_primitive(operation, flow);
    }
    return dispatch_typed(operation, flow);
}

Result Interpreter::dispatch_context(const ir::Operation& operation) {
    const std::optional<Intent> intent = translate_operation(operation);
    if (!intent) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "invalid-operation",
                        "operation could not be translated to backend work"}};
    }
    const Outcome outcome = planner_.dispatch(*intent);
    if (outcome.ok()) invalidate_projection();
    return from_backend(outcome);
}

Result Interpreter::dispatch_root_transaction(const ir::Operation& operation) {
    planner_.begin_transaction();
    FlowSession flow{*this, true};
    Result result{ir::ResultKind::Unknown,
                  ir::Failure{"", "internal", "operation did not run"}};
    try {
        result = dispatch_in_transaction(operation, flow);
    } catch (const std::exception& error) {
        planner_.rollback_transaction();
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "exception", error.what()}};
    } catch (...) {
        planner_.rollback_transaction();
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "exception", "operation failed"}};
    }
    if (flow.failed()) {
        planner_.rollback_transaction();
        return flow.failure();
    }
    if (!result.ok() || flow.writes == 0) {
        planner_.rollback_transaction();
        return result;
    }
    return commit_root_transaction(result, flow);
}

Result Interpreter::commit_root_transaction(Result result,
                                            FlowSession& flow) {
    ir::Report report;
    if (const auto* value = std::get_if<ir::Report>(&result.result)) {
        report = *value;
    }
    std::string summary = report.summary;
    if (summary.empty()) summary = report.operation;
    if (summary.empty()) summary = "operation changes";
    try {
        if (flow.only_event) {
            planner_.commit_transaction(*flow.only_event, flow.steps);
        } else {
            planner_.commit_transaction(
                event::PluginTransaction{summary, flow.steps}, flow.steps);
        }
    } catch (const std::exception& error) {
        planner_.rollback_transaction();
        return Result{ir::ResultKind::Change,
                      ir::Failure{"", "commit", error.what()}};
    }
    return result;
}

}  // namespace svg_editor::interpreter
