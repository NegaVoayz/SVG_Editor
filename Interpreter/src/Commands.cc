#include "Interpreter.hh"

#include <exception>
#include <string>
#include <utility>
#include <variant>

#include "Visitor.hh"

namespace svg_editor::interpreter {

namespace {

bool result_failed(const CommandResult& result) {
    const auto* value = std::get_if<ir::Result>(&result);
    return value != nullptr && !value->ok();
}

}  // namespace

CommandResult Interpreter::command_exception(std::string message) const {
    if (planner_.transaction_open()) planner_.rollback_transaction();
    return ir::Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "exception", std::move(message)}};
}

CommandResult Interpreter::invoke_read_command(UserReadFn callback,
                                               ParsedCommandView command) {
    try {
        ReadSession session{*this};
        ir::ReadFlow flow{&session, &ReadSession::callback};
        return callback(command, flow);
    } catch (const std::exception& error) {
        return command_exception(error.what());
    } catch (...) {
        return command_exception("command failed");
    }
}

CommandResult Interpreter::invoke_one_shot_command(UserOneShotFn callback,
                                                   ParsedCommandView command) {
    try {
        return execute_one_shot(callback, command);
    } catch (const std::exception& error) {
        return command_exception(error.what());
    } catch (...) {
        return command_exception("command failed");
    }
}

CommandResult Interpreter::execute_one_shot(UserOneShotFn callback,
                                            ParsedCommandView command) {
    const std::expected<ir::Operation, ir::Failure> operation =
        callback(command);
    if (!operation) {
        return ir::Result{operation.error().kind,
                          ir::Failure{operation.error()}};
    }
    return dispatch(*operation);
}

CommandResult Interpreter::invoke_write_command(UserWriteFn callback,
                                                ParsedCommandView command) {
    if (planner_.transaction_open()) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "nested-command",
                        "a write command cannot start a transaction"}};
    }
    if (!planner_.has_document()) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "no-document",
                        "no document. use 'init' or 'read' first"}};
    }
    try {
        return execute_write_command(callback, command);
    } catch (const std::exception& error) {
        return command_exception(error.what());
    } catch (...) {
        return command_exception("command failed");
    }
}

CommandResult Interpreter::execute_write_command(UserWriteFn callback,
                                                 ParsedCommandView command) {
    planner_.begin_transaction();
    FlowSession session{*this, true, true};
    ir::Flow flow{&session, &FlowSession::callback, true};
    IntentSession intent_session{*this, session};
    IntentFlow intents = make_intent_flow(intent_session);
    CommandResult result = callback(command, flow, intents);
    if (intent_session.has_failure()) {
        planner_.rollback_transaction();
        return intent_session.failure();
    }
    if (session.failed()) {
        planner_.rollback_transaction();
        return session.failure();
    }
    if (result_failed(result) || session.writes == 0) {
        planner_.rollback_transaction();
        return result;
    }
    return commit_command_result(std::move(result), session);
}

std::string Interpreter::command_summary(const CommandResult& result) const {
    const auto* value = std::get_if<ir::Result>(&result);
    if (value == nullptr) return "command changes";
    const auto* report = std::get_if<ir::Report>(&value->result);
    if (report == nullptr) return "command changes";
    if (!report->summary.empty()) return report->summary;
    if (!report->operation.empty()) return report->operation;
    return "command changes";
}

CommandResult Interpreter::commit_command_result(CommandResult result,
                                                 FlowSession& flow) {
    try {
        if (flow.only_event) {
            planner_.commit_transaction(*flow.only_event, flow.steps);
        } else {
            planner_.commit_transaction(
                event::PluginTransaction{command_summary(result), flow.steps},
                flow.steps);
        }
    } catch (const std::exception& error) {
        planner_.rollback_transaction();
        return ir::Result{ir::ResultKind::Change,
                          ir::Failure{"", "commit", error.what()}};
    }
    return result;
}

}  // namespace svg_editor::interpreter
