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
#include "Outcome.hh"
#include "Planner.hh"
#include "PluginRuntime.hh"
#include "Interpreter.hh"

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

Outcome invoke(svg_editor::plugin::PluginRuntime& runtime, std::vector<std::string> words) {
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
    svg_editor::plugin::PluginRuntime runtime{document, planner, interpreter, reserved};
    runtime.load(SVG_EDITOR_PLUGIN_TEST_DIR);

    CHECK(runtime.has_command("firstwin"));
    CHECK(runtime.has_command("batchtree"));
    CHECK(runtime.has_command("liar"));
    CHECK(!runtime.has_command("tree"));
    CHECK(has_warning(runtime.warnings(), "badload.dll"));
    CHECK(has_warning(runtime.warnings(), "bad_abi"));
    CHECK(has_warning(runtime.warnings(), "cannot replace built-in command 'tree'"));
    CHECK(has_warning(runtime.warnings(), "command 'firstwin' was already registered"));
    CHECK(runtime.help().find("batchtree") != std::string::npos);

    const Outcome first = invoke(runtime, {"firstwin"});
    CHECK(first.ok());
    CHECK(std::holds_alternative<View>(first.result));
    if (std::holds_alternative<View>(first.result)) {
        const View& view = std::get<View>(first.result);
        CHECK(std::holds_alternative<PluginText>(view));
        if (std::holds_alternative<PluginText>(view)) {
            CHECK(std::get<PluginText>(view).text == "first");
        }
    }

    const Outcome echoed = invoke(runtime, {"echoargs", "a b", "rgb(0, 255, 0)"});
    CHECK(echoed.ok());
    if (std::holds_alternative<View>(echoed.result) &&
        std::holds_alternative<PluginText>(std::get<View>(echoed.result))) {
        CHECK(std::get<PluginText>(std::get<View>(echoed.result)).text ==
              "echoargs|a b|rgb(0, 255, 0)");
    }

    const std::size_t before_bundle = document.position();
    const Outcome bundle = invoke(runtime, {"batchtree"});
    CHECK(bundle.ok());
    CHECK(bundle.kind == Kind::Change);
    CHECK(document.position() == before_bundle + 1);
    CHECK(document.find("fixture-bundle").has_value());
    CHECK(document.find("fixture-bundle-rect").has_value());
    CHECK(document.find("fixture-bundle-text").has_value());

    const std::size_t before_failure = document.position();
    const Outcome failure = invoke(runtime, {"badbatch"});
    CHECK(!failure.ok());
    CHECK(document.position() == before_failure);
    CHECK(!document.find("failed-bundle").has_value());

    const Outcome exploded = invoke(runtime, {"explode"});
    CHECK(!exploded.ok());
    CHECK(std::holds_alternative<Refusal>(exploded.result));
    if (std::holds_alternative<Refusal>(exploded.result)) {
        CHECK(std::holds_alternative<fault::PluginError>(std::get<Refusal>(exploded.result)));
    }

    // The registered Reads hint is intentionally wrong. The actual Outcome is ground
    // truth and the tree changed in one commit.
    const std::size_t before_liar = document.position();
    const Outcome liar = invoke(runtime, {"liar"});
    CHECK(liar.ok());
    CHECK(liar.kind == Kind::Change);
    CHECK(document.position() == before_liar + 1);
    CHECK(document.find("liar-node").has_value());

    return failures == 0 ? 0 : 1;
}
