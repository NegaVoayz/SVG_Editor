// The text front end, and the composition root: it owns the document and hands it to the
// Editor and FileSystem, then gives both write paths to the Planner. It gathers a line at
// the `svg> ` prompt, asks the parser for one structured instruction, hands that to the
// Planner and prints what comes back.
#include <cstddef>
#include <cstdlib>
#include <exception>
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

struct InstructionResult {
    bool ok;
    bool stop;
};

struct SessionResult {
    bool ok;
    bool exited;
};

// One visitor instead of a chain of tests: the parse either produced an
// instruction or the reason it could not.
struct RunInstruction {
    svg_editor::interpreter::Interpreter& interpreter;
    svg_editor::plugin::PluginRuntime& plugins;
    const CoreCommandRegistry& commands;

    InstructionResult operator()(const ParseError& error) const {
        if (!error.message.starts_with("error:")) std::cout << "error: ";
        std::cout << error.message << "\n";
        return {false, false};
    }

    // The one instruction the front end answers itself: what the commands are is what
    // this layer knows the syntax of, and no other layer has to.
    InstructionResult operator()(const Help&) const {
        std::cout << usage(commands);
        std::cout << interpreter.help();
        std::cout << plugins.help();
        return {true, false};
    }

    InstructionResult operator()(const Exit&) const { return {true, true}; }

    InstructionResult operator()(const Comment&) const { return {true, false}; }

    InstructionResult operator()(const svg_editor::operation::Operation& operation) const {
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
                                  const CoreCommandRegistry& commands, std::string_view instruction) {
    if (instruction.find_first_not_of(" \t\r\n") == std::string_view::npos) return {true, false};
    if (starts_comment(instruction)) return {true, false};

    const std::vector<std::string> words = tokenize(instruction);
    if (words.empty()) return {true, false};

    // A registered plugin operation phrase is checked before the core grammar. Exact
    // multi-word phrases such as `create box` therefore extend `create` without replacing
    // the reserved `create` verb itself.
    if (const auto parsed = interpreter.parse_operation(words)) {
        if (!*parsed) {
            std::cout << render(parsed->error()) << "\n";
            return {false, false};
        }
        return std::visit(RunInstruction{interpreter, plugins, commands}, Request{**parsed});
    }

    // Basic commands always win. A plugin is consulted only when its name is not one of
    // the compile-time verbs.
    if (commands.find(words.front()) == nullptr && plugins.has_command(words.front())) {
        const svg_editor::ir::Result outcome =
            plugins.invoke(svg_editor::plugin::ParsedCommandView{words});
        std::cout << render(outcome) << "\n";
        return {outcome.ok(), false};
    }
    return std::visit(RunInstruction{interpreter, plugins, commands}, parse_tokens(words, commands));
}

// Instructions are separated by ';', so one argument can drive a whole session.
SessionResult run_instructions(svg_editor::interpreter::Interpreter& interpreter,
                               svg_editor::plugin::PluginRuntime& plugins,
                               const CoreCommandRegistry& commands, std::string_view instructions) {
    bool ok = true;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = instructions.find(';', start);
        const std::string_view instruction =
            end == std::string_view::npos ? instructions.substr(start) : instructions.substr(start, end - start);
        // A comment runs to the end of the line, so a semicolon inside it is text,
        // not another instruction.
        if (starts_comment(instruction)) break;
        const InstructionResult result = run_instruction(interpreter, plugins, commands, instruction);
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
    const CoreCommandRegistry commands = make_core_command_registry();

    std::vector<std::string_view> built_in_names;
    built_in_names.reserve(commands.commands().size());
    for (const CoreCommand& command : commands.commands()) built_in_names.push_back(command.name);
    svg_editor::plugin::PluginRuntime plugins{interpreter, built_in_names};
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
        return run_instructions(interpreter, plugins, commands, instructions).ok ? 0 : 1;
    }

    std::cout << "svg-editor " SVG_EDITOR_VERSION " \xE2\x80\x94 type 'help' for commands\n";

    // The loop: a prompt, one line, one answer. Instructions are separated by ';', so one
    // line may carry a whole session's worth of them.
    for (;;) {
        std::cout << "svg> " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) break;
        if (run_instructions(interpreter, plugins, commands, line).exited) break;
    }
    return 0;
}
