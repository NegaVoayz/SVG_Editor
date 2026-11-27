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
#ifndef SVG_EDITOR_PLUGIN_CONFIG_ENABLED
#error "SVG_EDITOR_PLUGIN_CONFIG_ENABLED is required"
#endif
#ifndef SVG_EDITOR_PLUGIN_CONFIG_MANIFEST
#error "SVG_EDITOR_PLUGIN_CONFIG_MANIFEST is required"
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

bool has_warning(const std::vector<std::string>& warnings,
                 std::string_view fragment) {
    for (const std::string& warning : warnings) {
        if (warning.find(fragment) != std::string::npos) return true;
    }
    return false;
}

svg_editor::interpreter::CommandResult invoke(
    svg_editor::plugin::PluginRuntime& runtime,
    std::vector<std::string> words) {
    return runtime.invoke(
        svg_editor::interpreter::ParsedCommandView{words});
}

const svg_editor::ir::Result& result_of(
    const svg_editor::interpreter::CommandResult& outcome) {
    return std::get<svg_editor::ir::Result>(outcome);
}

}  // namespace

void check_loaded_registry() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    svg_editor::interpreter::Interpreter interpreter{planner};
    CHECK(planner.dispatch(Init{}).ok());

    const std::array<std::string_view, 1> reserved{{"tree"}};
    svg_editor::plugin::PluginRuntime runtime{interpreter, reserved};
    runtime.load(SVG_EDITOR_PLUGIN_TEST_DIR);

    CHECK(runtime.has_command("firstwin"));
    CHECK(runtime.has_command("make"));
    CHECK(runtime.has_command("echoargs"));
    CHECK(runtime.has_command("badread"));
    CHECK(runtime.has_command("say"));
    CHECK(runtime.has_command("one"));
    CHECK(!runtime.has_command("tree"));
    CHECK(has_warning(runtime.warnings(), "badload.dll"));
    CHECK(has_warning(runtime.warnings(),
                      "ABI version 5 does not match host version 14"));
    CHECK(has_warning(runtime.warnings(),
                      "cannot replace command 'tree'"));
    CHECK(has_warning(runtime.warnings(),
                      "cannot replace command 'firstwin'"));
    CHECK(has_warning(runtime.warnings(),
                      "duplicate frontend type 'fixture.type'"));
    CHECK(has_warning(runtime.warnings(),
                      "duplicate projection selector 'fixture'"));
    CHECK(!runtime.has_command("late-valid"));
    CHECK(has_warning(runtime.warnings(), "invalid command name"));
    CHECK(has_warning(runtime.warnings(), "invalid fixture schema"));
    CHECK(interpreter.has_type("fixture.type"));
    CHECK(!interpreter.has_type("fixture.second"));
    CHECK(interpreter.has_operation_handler("fixture.type",
                                            svg_editor::ir::OperationKind::Move));
    CHECK(!interpreter.has_operation_handler(
        "fixture.type", svg_editor::ir::OperationKind::Delete));
}

void check_command_outputs(svg_editor::plugin::PluginRuntime& runtime) {
    const svg_editor::interpreter::CommandResult first =
        invoke(runtime, {"firstwin"});
    const auto* first_text =
        std::get_if<svg_editor::interpreter::CommandOutput>(&first);
    CHECK(first_text != nullptr);
    if (first_text != nullptr) CHECK(first_text->text == "first");

    const svg_editor::interpreter::CommandResult echoed =
        invoke(runtime, {"echoargs", "a b", "rgb(0, 255, 0)"});
    const auto* echo_text =
        std::get_if<svg_editor::interpreter::CommandOutput>(&echoed);
    CHECK(echo_text != nullptr);
    if (echo_text != nullptr) {
        CHECK(echo_text->text == "echoargs|a b|rgb(0, 255, 0)");
    }
}

void check_transactional_commands(
    Document& document, svg_editor::plugin::PluginRuntime& runtime) {
    const std::size_t before_make = document.position();
    const auto made = invoke(runtime, {"make"});
    CHECK(std::holds_alternative<svg_editor::interpreter::CommandOutput>(made));
    CHECK(document.position() == before_make + 1);
    CHECK(document.find("fixture-created").has_value());

    const std::size_t before_read_failure = document.position();
    const auto badread = invoke(runtime, {"badread"});
    CHECK(!result_of(badread).ok());
    CHECK(document.position() == before_read_failure);
    CHECK(!document.find("forbidden").has_value());
}

void check_say_command(
    Document& document, svg_editor::interpreter::Interpreter& interpreter,
    svg_editor::plugin::PluginRuntime& runtime) {
    CHECK(interpreter.dispatch(
              svg_editor::ir::CreateNode{"paint", "svg:rect"})
              .ok());
    CHECK(interpreter.dispatch(
              svg_editor::ir::SetProperty{
                  svg_editor::ir::EntityRef::named("paint"), "fill", "green"})
              .ok());
    const std::size_t before_say = document.position();
    const auto said = invoke(runtime, {"say", "paint"});
    CHECK(result_of(said).ok());
    CHECK(document.position() == before_say + 1);
    CHECK(document.find("paint-color").has_value());
}

void check_one_and_failure(Document& document,
                           svg_editor::plugin::PluginRuntime& runtime) {
    const auto one = invoke(runtime, {"one"});
    CHECK(result_of(one).ok());
    CHECK(std::holds_alternative<svg_editor::ir::View>(
        result_of(one).result));

    const std::size_t before_failure = document.position();
    const auto exploded = invoke(runtime, {"explode"});
    const auto* failure =
        std::get_if<svg_editor::ir::Failure>(&result_of(exploded).result);
    CHECK(failure != nullptr);
    CHECK(document.position() == before_failure);
    if (failure != nullptr) CHECK(failure->code == "exception");
}

void check_loaded_commands() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    svg_editor::interpreter::Interpreter interpreter{planner};
    CHECK(planner.dispatch(Init{}).ok());
    const std::array<std::string_view, 1> reserved{{"tree"}};
    svg_editor::plugin::PluginRuntime runtime{interpreter, reserved};
    runtime.load(SVG_EDITOR_PLUGIN_TEST_DIR);
    check_command_outputs(runtime);
    check_transactional_commands(document, runtime);
    check_say_command(document, interpreter, runtime);
    check_one_and_failure(document, runtime);
}

void check_config_loading() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    svg_editor::interpreter::Interpreter interpreter{planner};
    const std::array<std::string_view, 1> reserved{{"tree"}};
    svg_editor::plugin::PluginRuntime runtime{interpreter, reserved};
    CHECK(runtime.load_config(SVG_EDITOR_PLUGIN_CONFIG_ENABLED));
    CHECK(runtime.has_command("firstwin"));
    CHECK(runtime.has_command("echoargs"));
    CHECK(!runtime.has_command("late-valid"));
}

void check_config_rollback() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    svg_editor::interpreter::Interpreter interpreter{planner};
    const std::array<std::string_view, 1> reserved{{"tree"}};
    svg_editor::plugin::PluginRuntime runtime{interpreter, reserved};
    CHECK(!runtime.load_config(SVG_EDITOR_PLUGIN_CONFIG_ROLLBACK));
    CHECK(!runtime.has_command("firstwin"));
    CHECK(has_warning(runtime.warnings(), "plugin not found: missing"));
    CHECK(has_warning(runtime.warnings(), "plugin config rejected"));

    CHECK(!runtime.load_config(SVG_EDITOR_PLUGIN_CONFIG_INVALID));
    CHECK(has_warning(runtime.warnings(), "invalid plugin config"));

    CHECK(!runtime.load_config(SVG_EDITOR_PLUGIN_CONFIG_MANIFEST));
    CHECK(has_warning(runtime.warnings(),
                      "plugin manifest mismatch: fixture.mismatch"));
    CHECK(!runtime.has_command("actual"));
}

int main() {
    check_loaded_registry();
    check_loaded_commands();
    check_config_loading();
    check_config_rollback();
    return failures == 0 ? 0 : 1;
}
