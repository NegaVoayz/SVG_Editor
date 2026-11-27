#include "BasicOperations.hh"

#include <expected>
#include <optional>

#include "../Common/StructuralIntent.hh"

namespace svg_editor::basic_plugin {

namespace {

std::expected<Outcome, ir::Result> structural_outcome(
    const ir::Operation& operation, interpreter::IntentFlow& intents) {
    const std::optional<Outcome> outcome =
        plugin_detail::execute_structural(operation, intents);
    if (!outcome) {
        return std::unexpected(failure(
            "unsupported-operation",
            "basic type does not support this operation"));
    }
    if (!outcome->ok()) {
        return std::unexpected(
            failure("intent-refused", "the backend refused the operation"));
    }
    return *outcome;
}

}  // namespace

ir::Result operate_structure(const ir::Operation& operation,
                             interpreter::IntentFlow& intents) {
    const std::expected<Outcome, ir::Result> outcome =
        structural_outcome(operation, intents);
    if (!outcome) return outcome.error();
    if (const std::optional<ir::Result> result = intents.last_result()) {
        return *result;
    }
    return failure("internal", "the accepted intent produced no result");
}

}  // namespace svg_editor::basic_plugin
