// The text front end, and the composition root: it owns the document and hands it to the
// Editor and FileSystem, then gives both write paths to the Planner. It gathers a line at
// the `svg> ` prompt, asks the parser for one structured instruction, hands that to the
// Planner and prints what comes back.
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <expected>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "Command.hh"
#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "IntentParser.hh"
#include "Interpreter.hh"
#include "Planner.hh"
#include "PluginRuntime.hh"
#include "Rendering.hh"

#ifndef SVG_EDITOR_VERSION
#define SVG_EDITOR_VERSION "unknown"
#endif

namespace {

const CoreCommandRegistry* active_commands = nullptr;

struct InstructionResult {
    bool ok;
    bool stop;
};

struct SessionResult {
    bool ok;
    bool exited;
};

std::expected<svg_editor::ir::Operation, svg_editor::ir::Failure>
run_core_one_shot(svg_editor::interpreter::ParsedCommandView command) {
    const Request request = parse_tokens(command.words, *active_commands);
    if (const auto* operation = std::get_if<svg_editor::ir::Operation>(&request)) {
        return *operation;
    }
    if (const auto* error = std::get_if<ParseError>(&request)) {
        return std::unexpected(
            svg_editor::ir::Failure{"", "parse", error->message});
    }
    return std::unexpected(svg_editor::ir::Failure{
        "", "parse", "this command is answered by the front end"});
}

svg_editor::interpreter::CommandResult run_core_read(
    svg_editor::interpreter::ParsedCommandView command,
    svg_editor::ir::ReadFlow& flow) {
    const CoreCommand* registration =
        active_commands->find(command.name());
    if (registration == nullptr || registration->read_flow == nullptr) {
        return svg_editor::ir::Result{
            svg_editor::ir::ResultKind::Unknown,
            svg_editor::ir::Failure{"", "unknown-command",
                                    "no core read handler for this command"}};
    }
    return registration->read_flow(command, flow);
}

bool native_command(std::string_view word) {
    return word == "help" || word == "exit" || word == "quit" ||
           word == "zoom";
}

void register_core_commands(
    svg_editor::plugin::PluginRuntime& plugins,
    const CoreCommandRegistry& commands) {
    for (const CoreCommand& command : commands.commands()) {
        if (native_command(command.name) || command.name == "create") continue;
        svg_editor::interpreter::UserCommandHandler handler =
            command.read_flow != nullptr
                ? svg_editor::interpreter::UserCommandHandler{
                      svg_editor::interpreter::UserReadFn{&run_core_read}}
                : svg_editor::interpreter::UserCommandHandler{
                      svg_editor::interpreter::UserOneShotFn{
                          &run_core_one_shot}};
        const std::string problem = plugins.add_builtin(
            command.name, std::move(handler));
        if (!problem.empty()) {
            std::cerr << "warning: " << problem << "\n";
        }
    }
}

// One visitor instead of a chain of tests: the parse either produced an
// instruction or the reason it could not.
struct RunInstruction {
    svg_editor::interpreter::Interpreter& interpreter;
    svg_editor::plugin::PluginRuntime& plugins;
    const CoreCommandRegistry& commands;
    float& zoom;

    InstructionResult operator()(const ParseError& error) const {
        if (!error.message.starts_with("error:")) std::cout << "error: ";
        std::cout << error.message << "\n";
        return {false, false};
    }

    // The one instruction the front end answers itself: what the commands are is what
    // this layer knows the syntax of, and no other layer has to.
    InstructionResult operator()(const Help&) const {
        std::cout << usage(commands);
        std::cout << plugins.help();
        return {true, false};
    }

    InstructionResult operator()(const Exit&) const { return {true, true}; }

    InstructionResult operator()(const Comment&) const { return {true, false}; }

    InstructionResult operator()(const Zoom& value) const {
        zoom = value.factor;
        std::cout << "zoom " << number_text(zoom) << "x\n";
        return {true, false};
    }

    InstructionResult operator()(const svg_editor::ir::Operation& operation) const {
        try {
            const svg_editor::interpreter::Result outcome =
                interpreter.dispatch(operation);
            // The renderer owns both directions of the boundary's wording: a view is the
            // drawing itself, an event is a sentence about what changed, and a refusal is
            // the sentence that explains why nothing did.
            std::cout << render(outcome) << "\n";
            return {outcome.ok(), false};
        } catch (const std::exception& error) {
            // The front end is the boundary: whatever a lower layer throws comes out
            // as a line here, never as a crash.
            std::cout << error.what() << "\n";
            return {false, false};
        }
    }

    template <class T>
    InstructionResult operator()(const T&) const {
        static_assert(!std::is_same_v<T, T>,
                      "no front-end handler for this request alternative");
        return {false, false};
    }
};

InstructionResult run_instruction(svg_editor::interpreter::Interpreter& interpreter,
                                  svg_editor::plugin::PluginRuntime& plugins,
                                  const CoreCommandRegistry& commands, float& zoom,
                                  std::string_view instruction) {
    if (instruction.find_first_not_of(" \t\r\n") == std::string_view::npos) return {true, false};
    if (starts_comment(instruction)) return {true, false};

    const std::vector<std::string> words = tokenize(instruction);
    if (words.empty()) return {true, false};

    if (native_command(words.front())) {
        return std::visit(RunInstruction{interpreter, plugins, commands, zoom},
                          parse_tokens(words, commands));
    }

    const svg_editor::interpreter::CommandResult outcome =
        plugins.invoke(svg_editor::interpreter::ParsedCommandView{words});
    if (const auto* text =
            std::get_if<svg_editor::interpreter::CommandOutput>(&outcome)) {
        std::cout << text->text << "\n";
        return {true, false};
    }
    const svg_editor::interpreter::Result result =
        std::get<svg_editor::interpreter::Result>(outcome);
    std::cout << render(result) << "\n";
    return {result.ok(), false};
}

// Instructions are separated by ';', so one argument can drive a whole session.
SessionResult run_instructions(svg_editor::interpreter::Interpreter& interpreter,
                               svg_editor::plugin::PluginRuntime& plugins,
                               const CoreCommandRegistry& commands, float& zoom,
                               std::string_view instructions) {
    bool ok = true;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = instructions.find(';', start);
        const std::string_view instruction =
            end == std::string_view::npos ? instructions.substr(start) : instructions.substr(start, end - start);
        // A comment runs to the end of the line, so a semicolon inside it is text,
        // not another instruction.
        if (starts_comment(instruction)) break;
        const InstructionResult result =
            run_instruction(interpreter, plugins, commands, zoom, instruction);
        ok = result.ok && ok;
        if (result.stop) return {ok, true};
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return {ok, false};
}

}  // namespace

int main(int argc, char** argv) {
    Document document;
    Editor editor{document};
    FileSystem file_system{document};
    Planner planner{document, editor, file_system};
    svg_editor::interpreter::Interpreter interpreter{document, planner};
    float zoom = 1.0F;
    const CoreCommandRegistry commands = make_core_command_registry();

    std::vector<std::string_view> built_in_names;
    built_in_names.reserve(commands.commands().size());
    for (const CoreCommand& command : commands.commands()) built_in_names.push_back(command.name);
    svg_editor::plugin::PluginRuntime plugins{interpreter, built_in_names};
    active_commands = &commands;
    register_core_commands(plugins, commands);
    const char* plugins_override = std::getenv("SVG_EDITOR_PLUGINS_DIR");
    plugins.load(plugins_override != nullptr
                     ? std::filesystem::path{plugins_override}
                     : svg_editor::plugin::PluginRuntime::executable_plugins_directory());
    for (const std::string& warning : plugins.warnings()) {
        std::cerr << "warning: " << warning << "\n";
    }

    if (argc > 1) {
        std::string instructions;
        for (int index = 1; index < argc; ++index) {
            if (index > 1) instructions += ' ';
            instructions += argv[index];
        }
        return run_instructions(interpreter, plugins, commands, zoom, instructions).ok ? 0 : 1;
    }

    std::cout << "svg-editor " SVG_EDITOR_VERSION " \xE2\x80\x94 type 'help' for commands\n";

    // The loop: a prompt, one line, one answer. Instructions are separated by ';', so one
    // line may carry a whole session's worth of them.
    for (;;) {
        std::cout << "svg> " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) break;
        if (run_instructions(interpreter, plugins, commands, zoom, line).exited) break;
    }
    return 0;
}
