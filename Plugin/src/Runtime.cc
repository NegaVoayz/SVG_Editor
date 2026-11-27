#include "PluginRuntime.hh"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace svg_editor::plugin {

namespace {

std::string lowercase(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}

bool valid_plugin_id(std::string_view id) {
    if (id.empty() || id.find('.') == std::string_view::npos) return false;
    return std::all_of(id.begin(), id.end(), [](char character) {
        return std::isalnum(static_cast<unsigned char>(character)) != 0 ||
               character == '.' || character == '-' || character == '_';
    });
}

std::string line(const CommandRegistration& command) {
    const std::string_view effect =
        command.effect == EffectHint::Reads ? "view" : "change";
    std::string result = "    ";
    result += effect;
    result.append(8 - effect.size(), ' ');
    result += command.name;
    if (command.name.size() < 20) result.append(20 - command.name.size(), ' ');
    else result += "  ";
    result += command.help;
    return result;
}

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

void PluginRuntime::load(const std::filesystem::path& directory) {
    if (loaded_) return;
    loaded_ = true;

#if defined(_WIN32)
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) return;

    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator iterator{directory, error}, end;
         !error && iterator != end; iterator.increment(error)) {
        if (!iterator->is_regular_file(error)) continue;
        const std::string extension =
            lowercase(iterator->path().extension().string());
        if (extension == ".dll") files.push_back(iterator->path());
    }
    if (error) {
        warnings_.push_back("cannot list plugin directory '" + directory.string() +
                            "': " + error.message());
        return;
    }
    std::sort(files.begin(), files.end(), [](const auto& left, const auto& right) {
        return lowercase(left.filename().string()) <
               lowercase(right.filename().string());
    });

    for (const std::filesystem::path& path : files) {
        const HMODULE module = LoadLibraryExW(
            path.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (module == nullptr) {
            warnings_.push_back(path.filename().string() +
                                ": cannot load DLL (error " +
                                std::to_string(GetLastError()) + ")");
            continue;
        }

        const AbiVersionFunction version =
            function_pointer<AbiVersionFunction>(module, abi_version_symbol);
        if (version == nullptr) {
            warnings_.push_back(path.filename().string() + ": missing " +
                                std::string{abi_version_symbol});
            FreeLibrary(module);
            continue;
        }
        if (version() != abi_version) {
            warnings_.push_back(path.filename().string() + ": ABI version " +
                                std::to_string(version()) +
                                " does not match host version " +
                                std::to_string(abi_version));
            FreeLibrary(module);
            continue;
        }

        const RegisterFunction register_commands =
            function_pointer<RegisterFunction>(module, register_symbol);
        const RegisterDataFunction register_data =
            function_pointer<RegisterDataFunction>(module, register_data_symbol);
        const RegisterOperationsFunction register_operations =
            function_pointer<RegisterOperationsFunction>(
                module, register_operations_symbol);
        const RegisterBriefsFunction register_briefs =
            function_pointer<RegisterBriefsFunction>(
                module, register_briefs_symbol);
        if (register_commands == nullptr && register_data == nullptr &&
            register_operations == nullptr && register_briefs == nullptr) {
            warnings_.push_back(path.filename().string() +
                                ": no registration entry point");
            FreeLibrary(module);
            continue;
        }

        CommandSet staged_commands;
        interpreter::DataPluginSet staged_data;
        interpreter::OperationPluginSet staged_operations;
        interpreter::BriefPluginSet staged_briefs;
        bool registration_failed = false;
        std::string registration_error;
        try {
            if (register_commands != nullptr) register_commands(staged_commands);
            if (register_data != nullptr) register_data(staged_data);
            if (register_operations != nullptr) {
                register_operations(staged_operations);
            }
            if (register_briefs != nullptr) register_briefs(staged_briefs);
        } catch (const std::exception& failure) {
            registration_failed = true;
            registration_error = failure.what();
        } catch (...) {
            registration_failed = true;
            registration_error = "unknown exception";
        }
        if (registration_failed) {
            warnings_.push_back(path.filename().string() +
                                ": registration failed: " + registration_error);
            FreeLibrary(module);
            continue;
        }

        bool invalid_registration = false;
        const auto reject = [&](std::string message) {
            warnings_.push_back(path.filename().string() + ": " +
                                std::move(message));
            invalid_registration = true;
        };

        for (const std::string& warning : staged_commands.warnings()) {
            reject(warning);
        }
        for (const CommandRegistration& command :
             staged_commands.commands()) {
            if (reserved(command.name) ||
                commands_.find(command.name) != nullptr) {
                reject("cannot replace command '" + command.name + "'");
            }
        }

        for (const std::string& warning : staged_data.warnings()) {
            reject(warning);
        }
        std::unordered_set<std::string> staged_types;
        for (const interpreter::DataRegistration& registration :
             staged_data.registrations()) {
            if (!valid_plugin_id(registration.plugin_id)) {
                reject("invalid data plugin id '" + registration.plugin_id + "'");
            }
            if (interpreter_.has_type(registration.descriptor.id)) {
                reject("duplicate frontend type '" + registration.descriptor.id +
                       "'");
            }
            staged_types.insert(registration.descriptor.id);
        }

        for (const std::string& warning : staged_operations.warnings()) {
            reject(warning);
        }
        for (const interpreter::OperationRegistration& registration :
             staged_operations.registrations()) {
            if (!valid_plugin_id(registration.plugin_id)) {
                reject("invalid operation plugin id '" +
                       registration.plugin_id + "'");
            }
            if (!staged_types.contains(registration.type_id) &&
                !interpreter_.has_type(registration.type_id)) {
                reject("operation plugin names an unregistered type '" +
                       registration.type_id + "'");
            }
            for (const interpreter::TypeOperationRegistration& handler :
                 registration.handlers) {
                if (interpreter_.has_operation_handler(registration.type_id,
                                                       handler.kind)) {
                    reject("duplicate operation handler for '" +
                           registration.type_id + "'");
                }
            }
        }
        for (const std::string& warning : staged_briefs.warnings()) {
            reject(warning);
        }
        for (const interpreter::BriefRegistration& registration :
             staged_briefs.registrations()) {
            if (!valid_plugin_id(registration.plugin_id)) {
                reject("invalid brief plugin id '" + registration.plugin_id + "'");
            }
            if (!registration.type_id.empty() &&
                !staged_types.contains(registration.type_id) &&
                !interpreter_.has_type(registration.type_id)) {
                reject("brief plugin names an unregistered type '" +
                       registration.type_id + "'");
            }
        }
        if (invalid_registration) {
            FreeLibrary(module);
            continue;
        }

        for (const CommandRegistration& command :
             staged_commands.commands()) {
            if (!commands_.add(command.name, command.help, command.execute)) {
                reject("could not register command '" + command.name + "'");
            }
        }
        interpreter_.merge(staged_data, path.filename().string());
        interpreter_.merge(staged_operations, path.filename().string());
        interpreter_.merge(staged_briefs, path.filename().string());
        if (invalid_registration) {
            FreeLibrary(module);
            continue;
        }

        for (const std::string& warning : interpreter_.warnings()) {
            if (warning.starts_with(path.filename().string() + ":")) {
                warnings_.push_back(warning);
            }
        }
        modules_.push_back(NativeModule{module});
    }
#else
    static_cast<void>(directory);
#endif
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
    const CommandRegistration* registration =
        commands_.find(command.words);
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
            return std::filesystem::path{
                       std::wstring{buffer.data(), length}}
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
