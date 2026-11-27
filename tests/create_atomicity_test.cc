// Every Basic DLL type creates through one top-level tree flow and therefore advances
// exactly one history position, including text and hidden-child composite edits.
#include <array>
#include <cstdio>
#include <optional>
#include <span>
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

#ifndef SVG_EDITOR_BASIC_PLUGIN_DIR
#error "SVG_EDITOR_BASIC_PLUGIN_DIR is required"
#endif

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

struct Sample {
    std::vector<std::string> words;
    std::string id;
    std::string type;
    std::string field;
    std::string value;
};

const std::array samples{
    Sample{{"create", "rect", "r", "0", "0", "1", "1"}, "r", "svg:rect", "x", "2"},
    Sample{{"create", "circle", "c", "1", "1", "1"}, "c", "svg:circle", "class",
           "round"},
    Sample{{"create", "ellipse", "e", "1", "1", "2", "1"}, "e", "svg:ellipse",
           "cx", "3"},
    Sample{{"create", "line", "l", "0", "0", "1", "1"}, "l", "svg:line", "x2",
           "4"},
    Sample{{"create", "polygon", "p", "0,0", "10,0", "5,10"}, "p", "svg:polygon",
           "fill", "red"},
    Sample{{"create", "text", "t", "0", "0", "hello"}, "t", "svg:text", "text",
           "changed"},
    Sample{{"create", "g", "g"}, "g", "svg:g", "opacity", "0.5"},
};

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    for (const Sample& sample : samples) {
        Document document;
        Editor editor{document};
        FileSystem files{document};
        Planner planner{document, editor, files};
        svg_editor::interpreter::Interpreter interpreter{document, planner};
        svg_editor::plugin::PluginRuntime plugins{
            interpreter, std::span<const std::string_view>{}};
        plugins.load(SVG_EDITOR_BASIC_PLUGIN_DIR);

        CHECK(interpreter.dispatch(svg_editor::ir::Init{}).ok());
        CHECK(interpreter.has_type(sample.type));
        const std::size_t before_depth = document.depth();
        const std::size_t before_position = document.position();

        const svg_editor::interpreter::CommandResult command =
            plugins.invoke(svg_editor::interpreter::ParsedCommandView{
                sample.words});
        CHECK(std::holds_alternative<svg_editor::ir::Result>(command));
        if (!std::holds_alternative<svg_editor::ir::Result>(command)) continue;
        const svg_editor::interpreter::Result outcome =
            std::get<svg_editor::ir::Result>(command);
        CHECK(outcome.ok());
        CHECK(document.depth() == before_depth + 1);
        CHECK(document.position() == before_position + 1);
        CHECK(document.find(sample.id).has_value());

        const svg_editor::interpreter::Result assigned =
            interpreter.dispatch(svg_editor::ir::SetProperty{
                svg_editor::ir::EntityRef::named(sample.id), sample.field,
                sample.value});
        CHECK(assigned.ok());
        CHECK(document.position() == before_position + 2);
        CHECK(!document.undo().empty());
        CHECK(document.position() == before_position + 1);
        CHECK(document.find(sample.id).has_value());

        CHECK(!document.undo().empty());
        CHECK(document.position() == before_position);
        CHECK(!document.find(sample.id).has_value());
    }

    // The interpreter selects a different Basic registration for each projected type.
    {
        Document document;
        Editor editor{document};
        FileSystem files{document};
        Planner planner{document, editor, files};
        svg_editor::interpreter::Interpreter interpreter{document, planner};
        svg_editor::plugin::PluginRuntime plugins{
            interpreter, std::span<const std::string_view>{}};
        plugins.load(SVG_EDITOR_BASIC_PLUGIN_DIR);

        CHECK(interpreter.dispatch(svg_editor::ir::Init{}).ok());
        CHECK(interpreter.dispatch(
                  svg_editor::ir::CreateNode{"r", "svg:rect"}).ok());
        CHECK(interpreter.dispatch(
                  svg_editor::ir::CreateNode{"c", "svg:circle"}).ok());

        const std::size_t before_rect = document.position();
        const svg_editor::interpreter::Result rect_cx =
            interpreter.dispatch(svg_editor::ir::SetProperty{
                svg_editor::ir::EntityRef::named("r"), "cx", "3"});
        CHECK(!rect_cx.ok());
        CHECK(document.position() == before_rect);
        CHECK(interpreter.dispatch(svg_editor::ir::SetProperty{
                  svg_editor::ir::EntityRef::named("c"), "cx", "3"}).ok());

        CHECK(interpreter.dispatch(
                  svg_editor::ir::CreateNode{"plain-box", "svg:g"}).ok());
        CHECK(interpreter.dispatch(svg_editor::ir::WriteProperty{
                  {"plain-box", "data-kind"}, std::string{"box"}}).ok());
        std::optional<svg_editor::ir::Entity> plain =
            interpreter.entity("plain-box");
        CHECK(plain.has_value());
        if (plain) CHECK(plain->type == "svg:g");
        CHECK(interpreter.dispatch(svg_editor::ir::SetProperty{
                  svg_editor::ir::EntityRef::named("plain-box"), "fill", "red"})
                  .ok());
    }

    if (failures != 0) {
        std::printf("create_atomicity: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("create_atomicity: all checks passed\n");
    return 0;
}
