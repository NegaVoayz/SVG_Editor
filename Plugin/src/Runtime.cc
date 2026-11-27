#include "PluginRuntime.hh"

#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace svg_editor::plugin {

namespace {

std::string line(const CommandRegistration& command) {
    const std::string_view effect =
        command.effect == EffectHint::Reads ? "view" : "change";
    std::string result = "    ";
    result += effect;
    result.append(8 - effect.size(), ' ');
    result += command.name;
    if (command.name.size() < 20) {
        result.append(20 - command.name.size(), ' ');
    } else {
        result += "  ";
    }
    result += command.help;
    return result;
}

#if defined(_WIN32)
template<typename Function>
Function function_pointer(HMODULE module, std::string_view name) {
    const FARPROC address = GetProcAddress(module, name.data());
    if (address == nullptr) return nullptr;
    static_assert(sizeof(Function) == sizeof(address),
                  "function pointers must fit a FARPROC");
    Function result{};
    std::memcpy(&result, &address, sizeof(result));
    return result;
}
#endif

}  // namespace

PluginRuntime::PluginRuntime(
    interpreter::Interpreter& interpreter,
    std::span<const std::string_view> reserved_names)
    : interpreter_(interpreter) {
    reserved_names_.reserve(reserved_names.size());
    for (const std::string_view name : reserved_names) {
        reserved_names_.emplace_back(name);
    }
}

PluginRuntime::~PluginRuntime() {
#if defined(_WIN32)
    commands_ = CommandSet{};
    for (auto module = modules_.rbegin(); module != modules_.rend(); ++module) {
        if (module->handle != nullptr) {
            FreeLibrary(static_cast<HMODULE>(module->handle));
        }
    }
#endif
}

bool PluginRuntime::reserved(std::string_view name) const {
    return std::find(reserved_names_.begin(), reserved_names_.end(), name) !=
           reserved_names_.end();
}

std::string PluginRuntime::add_builtin(
    std::string name, interpreter::UserCommandHandler handler) {
    if (!commands_.add(name, {}, std::move(handler), true)) {
        return commands_.warnings().back();
    }
    return {};
}

bool PluginRuntime::has_command(std::string_view name) const {
    return commands_.find(name) != nullptr;
}

std::string PluginRuntime::help() const {
    std::string text;
    for (const CommandRegistration& command : commands_.commands()) {
        if (command.builtin || command.help.empty()) continue;
        if (text.empty()) text = "  plugins\n";
        text += line(command);
        text += '\n';
    }
    return text;
}

CommandResult PluginRuntime::invoke(ParsedCommandView command) {
    const CommandRegistration* registration = commands_.find(command.words);
    if (registration == nullptr) {
        if (command.words.size() >= 2 && command.words.front() == "create") {
            return ir::Result{
                ir::ResultKind::Unknown,
                ir::Failure{"", "unknown-shape",
                            "unknown shape type: " + command.words[1] +
                                " (is the plugin loaded?)"}};
        }
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "unknown-command",
                        "unknown instruction \"" +
                            std::string{command.name()} + "\", try \"help\""}};
    }
    return interpreter_.invoke_command(registration->execute, command);
}

std::filesystem::path PluginRuntime::executable_plugins_directory() {
#if defined(_WIN32)
    std::vector<wchar_t> buffer(1024);
    for (;;) {
        const DWORD length = GetModuleFileNameW(
            nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1) {
            return std::filesystem::path{std::wstring{buffer.data(), length}}
                       .parent_path() /
                   "plugins";
        }
        buffer.resize(buffer.size() * 2);
    }
#else
    return std::filesystem::current_path() / "plugins";
#endif
}

}  // namespace svg_editor::plugin
