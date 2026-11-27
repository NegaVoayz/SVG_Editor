#include "Session.hh"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <expected>
#include <filesystem>
#include <iostream>
#include <optional>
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

struct InstructionSlice {
    std::string_view instruction;
    std::string_view remainder;
    bool at_end;
};

struct CommandLineOptions {
    std::optional<std::filesystem::path> config;
    int instruction_start = 1;
    std::string error;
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
    const CoreCommand* registration = active_commands->find(command.name());
    if (registration == nullptr || registration->read_flow == nullptr) {
        return svg_editor::ir::Result{
            svg_editor::ir::ResultKind::Unknown,
            svg_editor::ir::Failure{"", "unknown-command",
                                    "no core read handler for this command"}};
    }
    return registration->read_flow(command, flow);
}

bool native_command(std::string_view word) {
    static constexpr std::array<std::string_view, 4> names{
        "help", "exit", "quit", "zoom"};
    return std::ranges::find(names, word) != names.end();
}

bool skipped_core_command(const CoreCommand& command) {
    return native_command(command.name) || command.name == "create";
}

svg_editor::interpreter::UserCommandHandler handler_for(
    const CoreCommand& command) {
    if (command.read_flow != nullptr) {
        return svg_editor::interpreter::UserReadFn{&run_core_read};
    }
    return svg_editor::interpreter::UserOneShotFn{&run_core_one_shot};
}

void register_core_command(svg_editor::plugin::PluginRuntime& plugins,
                           const CoreCommand& command) {
    const std::string problem =
        plugins.add_builtin(command.name, handler_for(command));
    if (!problem.empty()) std::cerr << "warning: " << problem << "\n";
}

void register_core_commands(
    svg_editor::plugin::PluginRuntime& plugins,
    const CoreCommandRegistry& commands) {
    for (const CoreCommand& command : commands.commands()) {
        if (skipped_core_command(command)) continue;
        register_core_command(plugins, command);
    }
}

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
            std::cout << render(outcome) << "\n";
            return {outcome.ok(), false};
        } catch (const std::exception& error) {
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

InstructionResult run_native(
    svg_editor::interpreter::Interpreter& interpreter,
    svg_editor::plugin::PluginRuntime& plugins,
    const CoreCommandRegistry& commands, float& zoom,
    const std::vector<std::string>& words) {
    return std::visit(RunInstruction{interpreter, plugins, commands, zoom},
                      parse_tokens(words, commands));
}

InstructionResult run_plugin(svg_editor::plugin::PluginRuntime& plugins,
                             const std::vector<std::string>& words) {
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

InstructionResult dispatch_words(
    svg_editor::interpreter::Interpreter& interpreter,
    svg_editor::plugin::PluginRuntime& plugins,
    const CoreCommandRegistry& commands, float& zoom,
    const std::vector<std::string>& words) {
    if (words.empty()) return {true, false};
    if (native_command(words.front())) {
        return run_native(interpreter, plugins, commands, zoom, words);
    }
    return run_plugin(plugins, words);
}

InstructionResult run_instruction(
    svg_editor::interpreter::Interpreter& interpreter,
    svg_editor::plugin::PluginRuntime& plugins,
    const CoreCommandRegistry& commands, float& zoom,
    std::string_view instruction) {
    if (instruction.find_first_not_of(" \t\r\n") == std::string_view::npos) {
        return {true, false};
    }
    if (starts_comment(instruction)) return {true, false};
    return dispatch_words(interpreter, plugins, commands, zoom,
                          tokenize(instruction));
}

InstructionSlice next_instruction(std::string_view remainder) {
    if (starts_comment(remainder)) return {remainder, {}, true};
    const std::size_t end = remainder.find(';');
    if (end == std::string_view::npos) return {remainder, {}, true};
    return {remainder.substr(0, end), remainder.substr(end + 1), false};
}

bool should_stop(const InstructionResult& result,
                 const InstructionSlice& slice) {
    if (result.stop) return true;
    return slice.at_end;
}

bool both_ok(bool result_ok, bool previous_ok) {
    return result_ok && previous_ok;
}

SessionResult run_instructions(
    svg_editor::interpreter::Interpreter& interpreter,
    svg_editor::plugin::PluginRuntime& plugins,
    const CoreCommandRegistry& commands, float& zoom,
    std::string_view instructions) {
    bool ok = true;
    std::string_view remaining = instructions;
    for (;;) {
        const InstructionSlice slice = next_instruction(remaining);
        const InstructionResult result =
            run_instruction(interpreter, plugins, commands, zoom,
                            slice.instruction);
        ok = both_ok(result.ok, ok);
        if (should_stop(result, slice)) return {ok, result.stop};
        remaining = slice.remainder;
    }
}

std::vector<std::string_view> built_in_names(
    const CoreCommandRegistry& commands) {
    std::vector<std::string_view> names;
    names.reserve(commands.commands().size());
    for (const CoreCommand& command : commands.commands()) {
        names.push_back(command.name);
    }
    return names;
}

std::filesystem::path plugins_directory() {
    const char* override_path = std::getenv("SVG_EDITOR_PLUGINS_DIR");
    if (override_path != nullptr) return std::filesystem::path{override_path};
    return svg_editor::plugin::PluginRuntime::executable_plugins_directory();
}

std::string join_arguments(int start, int argc, char** argv) {
    std::string instructions;
    for (int index = start; index < argc; ++index) {
        if (index > start) instructions += ' ';
        instructions += argv[index];
    }
    return instructions;
}

bool run_batch(svg_editor::interpreter::Interpreter& interpreter,
               svg_editor::plugin::PluginRuntime& plugins,
               const CoreCommandRegistry& commands, float& zoom,
               int start, int argc, char** argv) {
    return run_instructions(interpreter, plugins, commands, zoom,
                            join_arguments(start, argc, argv))
        .ok;
}

bool requests_config(int argc, char** argv) {
    if (argc <= 1) return false;
    return std::string_view{argv[1]} == "--config";
}

CommandLineOptions command_line_options(int argc, char** argv) {
    CommandLineOptions result;
    if (!requests_config(argc, argv)) return result;
    if (argc <= 2) {
        result.error = "--config needs a path";
        return result;
    }
    result.config = std::filesystem::path{argv[2]};
    result.instruction_start = 3;
    return result;
}

bool load_plugins(svg_editor::plugin::PluginRuntime& plugins,
                  const CommandLineOptions& options) {
    if (!options.config) {
        plugins.load(plugins_directory());
        return true;
    }
    return plugins.load_config(*options.config);
}

void print_plugin_messages(
    svg_editor::plugin::PluginRuntime& plugins, bool config_loaded) {
    const char* prefix = config_loaded ? "warning: " : "error: ";
    for (const std::string& warning : plugins.warnings()) {
        std::cerr << prefix << warning << "\n";
    }
}

bool read_line(std::string& line) {
    std::cout << "svg> " << std::flush;
    return static_cast<bool>(std::getline(std::cin, line));
}

void run_interactive(svg_editor::interpreter::Interpreter& interpreter,
                     svg_editor::plugin::PluginRuntime& plugins,
                     const CoreCommandRegistry& commands, float& zoom) {
    std::string line;
    while (read_line(line)) {
        if (run_instructions(interpreter, plugins, commands, zoom, line).exited) {
            break;
        }
    }
}

int exit_code(bool ok) { return ok ? 0 : 1; }

}  // namespace

int run_cli(int argc, char** argv) {
    const CommandLineOptions options = command_line_options(argc, argv);
    if (!options.error.empty()) {
        std::cerr << "error: " << options.error << "\n";
        return 1;
    }

    Document document;
    Editor editor{document};
    FileSystem file_system{document};
    Planner planner{document, editor, file_system};
    svg_editor::interpreter::Interpreter interpreter{planner};
    float zoom = 1.0F;
    const CoreCommandRegistry commands = make_core_command_registry();
    svg_editor::plugin::PluginRuntime plugins{
        interpreter, built_in_names(commands)};
    active_commands = &commands;
    register_core_commands(plugins, commands);
    const bool config_loaded = load_plugins(plugins, options);
    print_plugin_messages(plugins, config_loaded);

    if (argc > options.instruction_start) {
        return exit_code(run_batch(interpreter, plugins, commands, zoom,
                                   options.instruction_start, argc, argv));
    }
    std::cout << "svg-editor " SVG_EDITOR_VERSION
              << " \xE2\x80\x94 type 'help' for commands\n";
    run_interactive(interpreter, plugins, commands, zoom);
    return 0;
}
