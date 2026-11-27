#pragma once

#include <cstdio>
#include <expected>
#include <generator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Interpreter.hh"
#include "Planner.hh"
#include "PluginRuntime.hh"

namespace flow_test {

using namespace svg_editor;
using namespace svg_editor::interpreter;

inline int failures = 0;
inline bool intent_rst_observed = false;

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

inline LengthPercentage units(float value) {
    return Length{value, Length::Unit::UserUnit};
}

inline ir::Result report(std::string summary) {
    ir::Report value;
    value.kind = ir::ResultKind::Change;
    value.operation = "flow-test";
    value.summary = std::move(summary);
    return ir::Result{value.kind, std::move(value)};
}

inline ir::Result failure(std::string code, std::string message) {
    return ir::Result{
        ir::ResultKind::Unknown,
        ir::Failure{"flow-test", std::move(code), std::move(message)}};
}

inline bool submit(ir::Flow& flow, ir::Operation operation) {
    return flow.execute(std::move(operation)).ok();
}

std::expected<ProjectedEntity, ir::Failure> project_flow(
    ir::EntityRef node, ReadIntentFlow& flow);
std::generator<std::string> empty_brief(const ir::Entity&,
                                        ReadIntentFlow&);
std::generator<std::string> decorated_brief(const ir::Entity&,
                                            ReadIntentFlow&);
ir::Result move_flow(ir::OperationKind, const ir::Operation&,
                     const TargetContext&, IntentFlow&);
CommandResult bad_read(ParsedCommandView, ir::ReadFlow&);
CommandResult read_change(ParsedCommandView, ir::ReadFlow&);
CommandResult write_flow(ParsedCommandView, ir::Flow&, IntentFlow&);
std::expected<ir::Operation, ir::Failure> one_shot(ParsedCommandView);
CommandResult invoke(Interpreter& interpreter, UserCommandHandler handler,
                     std::vector<std::string> words);

struct Fixture {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    plugin::PluginRuntime plugins{
        interpreter, std::span<const std::string_view>{}};

    Fixture() { plugins.load(SVG_EDITOR_BASIC_PLUGIN_DIR); }
};

}  // namespace flow_test

#define CHECK(condition) flow_test::check((condition), #condition, __LINE__)
