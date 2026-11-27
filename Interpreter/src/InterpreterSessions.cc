#include "Interpreter.hh"

#include <string>
#include <utility>

namespace svg_editor::interpreter {

Result Interpreter::ReadSession::execute(const ir::Operation& operation) {
    if (failure_) return *failure_;
    Result result = [&] {
        if (ir::operation_access(operation) != ir::Access::Read) {
            return Result{
                ir::ResultKind::Unknown,
                ir::Failure{"", "write-in-read-flow",
                            "a read-only command cannot write the document"}};
        }
        return interpreter.execute_read(operation);
    }();
    if (!result.ok()) failure_ = result;
    return result;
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

void Interpreter::IntentSession::record_failure(const Outcome& outcome) {
    failure_ = interpreter_.from_backend(outcome);
}

std::optional<Result> Interpreter::IntentSession::last_result() const {
    return last_result_;
}

bool Interpreter::IntentSession::has_failure() const {
    return failure_.has_value();
}

const Result& Interpreter::IntentSession::failure() const {
    return *failure_;
}

}  // namespace svg_editor::interpreter
