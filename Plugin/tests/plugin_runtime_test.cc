#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Interpreter.hh"
#include "Planner.hh"
#include "PluginRuntime.hh"

#ifndef SVG_EDITOR_PLUGIN_TEST_DIR
#error "SVG_EDITOR_PLUGIN_TEST_DIR is required"
#endif

namespace {

int failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition);         \
            ++failures;                                                      \
        }                                                                    \
    } while (false)

bool has_warning(const std::vector<std::string>& warnings, std::string_view fragment) {
    for (const std::string& warning : warnings) {
        if (warning.find(fragment) != std::string::npos) return true;
    }
    return false;
}

svg_editor::ir::Result invoke(svg_editor::plugin::PluginRuntime& runtime,
                              std::vector<std::string> words) {
    return runtime.invoke(svg_editor::plugin::ParsedCommandView{words});
}

}  // namespace

int main() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    svg_editor::interpreter::Interpreter interpreter{document, planner};
    CHECK(planner.dispatch(Init{}).ok());

    const std::array<std::string_view, 1> reserved{{"tree"}};
    svg_editor::plugin::PluginRuntime runtime{interpreter, reserved};
    runtime.load(SVG_EDITOR_PLUGIN_TEST_DIR);

    CHECK(runtime.has_command("firstwin"));
    CHECK(runtime.has_command("make"));
    CHECK(runtime.has_command("echoargs"));
    CHECK(!runtime.has_command("tree"));
    CHECK(has_warning(runtime.warnings(), "badload.dll"));
    CHECK(has_warning(runtime.warnings(), "bad_abi"));
    CHECK(has_warning(runtime.warnings(), "cannot replace built-in command 'tree'"));
    CHECK(has_warning(runtime.warnings(), "command 'firstwin' was already registered"));
    CHECK(has_warning(runtime.warnings(), "invalid fixture schema"));
    CHECK(has_warning(interpreter.warnings(), "duplicate frontend type 'fixture.type'"));
    CHECK(has_warning(interpreter.warnings(), "duplicate operation registration"));
    CHECK(interpreter.has_type("fixture.type"));
    CHECK(interpreter.has_operation_phrase("fixture create"));

    const svg_editor::ir::Result first = invoke(runtime, {"firstwin"});
    CHECK(first.ok());
    if (first.ok()) {
        const auto* view = std::get_if<svg_editor::ir::View>(&first.result);
        CHECK(view != nullptr);
        if (view != nullptr) {
            const auto* text = std::get_if<svg_editor::ir::TextValue>(view);
            CHECK(text != nullptr);
            if (text != nullptr) CHECK(text->text == "first");
        }
    }

    const svg_editor::ir::Result echoed =
        invoke(runtime, {"echoargs", "a b", "rgb(0, 255, 0)"});
    CHECK(echoed.ok());
    if (const auto* view = std::get_if<svg_editor::ir::View>(&echoed.result)) {
        if (const auto* text = std::get_if<svg_editor::ir::TextValue>(view)) {
            CHECK(text->text == "echoargs|a b|rgb(0, 255, 0)");
        }
    }

    const std::size_t before_make = document.position();
    const svg_editor::ir::Result made = invoke(runtime, {"make"});
    CHECK(made.ok());
    CHECK(made.kind == svg_editor::ir::ResultKind::Change);
    CHECK(document.position() == before_make + 1);
    CHECK(document.find("fixture-created").has_value());

    const std::size_t before_failure = document.position();
    const svg_editor::ir::Result exploded = invoke(runtime, {"explode"});
    CHECK(!exploded.ok());
    CHECK(document.position() == before_failure);
    if (const auto* failure = std::get_if<svg_editor::ir::Failure>(&exploded.result)) {
        CHECK(failure->code == "exception");
    }

    const std::vector<std::string> words{"fixture", "create"};
    const auto parsed = interpreter.parse_operation(words);
    CHECK(parsed.has_value());
    CHECK(parsed.has_value() && parsed->has_value());
    if (parsed.has_value() && parsed->has_value()) {
        const svg_editor::ir::Result report = interpreter.dispatch(**parsed);
        CHECK(report.ok());
        if (const auto* value = std::get_if<svg_editor::ir::Report>(&report.result)) {
            CHECK(value->summary == "fixture operation");
        }
    }
    CHECK(!interpreter.parse_operation(std::array<std::string, 1>{"nothing"}).has_value());

    return failures == 0 ? 0 : 1;
}
