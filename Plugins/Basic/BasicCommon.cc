#include "BasicCommon.hh"

#include <string>
#include <utility>

namespace svg_editor::basic_plugin {

ir::Result success(std::string summary) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "basic";
    report.summary = std::move(summary);
    return ir::Result{report.kind, std::move(report)};
}

ir::Result failure(std::string code, std::string message, std::string owner) {
    return ir::Result{ir::ResultKind::Change,
                      ir::Failure{std::move(owner), std::move(code),
                                  std::move(message)}};
}

std::optional<ir::Result> execute(ir::Flow& flow, ir::Operation operation) {
    ir::Result result = flow.execute(std::move(operation));
    if (!result.ok()) return result;
    return std::nullopt;
}

std::optional<ir::Result> write(ir::Flow& flow, std::string node,
                                std::string name, ir::Value value) {
    return execute(flow, ir::WriteProperty{
                             ir::PropertyRef{std::move(node), std::move(name)},
                             std::move(value)});
}

std::optional<ir::Result> execute_sequence(
    ir::Flow& flow, const std::vector<ir::Operation>& operations) {
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = execute(flow, operation)) {
            return failed;
        }
    }
    return std::nullopt;
}

bool needs_quotes(std::string_view text) {
    if (text.empty()) return true;
    return text.find_first_of(" \t\r\n\"\\") != std::string_view::npos;
}

bool needs_escape(char character) {
    return character == '"' || character == '\\';
}

std::string escaped_text(std::string_view text) {
    std::string escaped;
    for (const char character : text) {
        if (needs_escape(character)) escaped.push_back('\\');
        escaped.push_back(character);
    }
    return escaped;
}

std::string quoted_if_needed(std::string_view text) {
    if (!needs_quotes(text)) return std::string{text};
    return "\"" + escaped_text(text) + "\"";
}

}  // namespace svg_editor::basic_plugin
