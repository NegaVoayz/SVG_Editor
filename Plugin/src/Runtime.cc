#include "PluginRuntime.hh"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace svg_editor::plugin {

namespace {

class Session final : public PluginSession {
public:
    explicit Session(interpreter::Interpreter& interpreter) : interpreter_(interpreter) {}

    bool has_document() const override {
        const ir::TreeView tree = interpreter_.tree();
        return !tree.rows.empty();
    }
    ir::TreeView tree() override { return interpreter_.tree(); }
    std::optional<ir::Entity> entity(std::string_view id) override {
        return interpreter_.entity(id);
    }
    std::optional<ir::Entity> parent(std::string_view id) override {
        return interpreter_.parent(id);
    }
    ir::Result submit(const operation::Operation& operation) override {
        return interpreter_.dispatch(operation);
    }

private:
    interpreter::Interpreter& interpreter_;
};

std::string lowercase(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}

bool valid_plugin_id(std::string_view id) {
    if (id.empty() || id.find('.') == std::string_view::npos) return false;
    return std::all_of(id.begin(), id.end(), [](char character) {
        return std::isalnum(static_cast<unsigned char>(character)) != 0 || character == '.' ||
               character == '-' || character == '_';
    });
}

std::vector<std::string_view> words_of(std::string_view phrase) {
    std::vector<std::string_view> words;
    std::size_t begin = 0;
    while (begin < phrase.size()) {
        const std::size_t end = phrase.find(' ', begin);
        words.push_back(phrase.substr(begin, end == std::string_view::npos
                                                 ? std::string_view::npos
                                                 : end - begin));
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return words;
}

std::string line(const CommandRegistration& command) {
    const std::string_view effect = command.effect == EffectHint::Reads ? "view" : "change";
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
    static_assert(sizeof(Function) == sizeof(address), "function pointers must fit a FARPROC");
    Function result{};
    std::memcpy(&result, &address, sizeof(result));
    return result;
}

}  // namespace

PluginRuntime::PluginRuntime(interpreter::Interpreter& interpreter,
                             std::span<const std::string_view> reserved_names)
    : interpreter_(interpreter) {
    reserved_names_.reserve(reserved_names.size());
    for (const std::string_view name : reserved_names) reserved_names_.emplace_back(name);
}

PluginRuntime::~PluginRuntime() {
#if defined(_WIN32)
    // No host object may retain a pointer into a module after it is unloaded.
    commands_ = CommandSet{};
    for (auto module = modules_.rbegin(); module != modules_.rend(); ++module) {
        if (module->handle != nullptr) {
            FreeLibrary(static_cast<HMODULE>(module->handle));
        }
    }
#endif
}

bool PluginRuntime::reserved(std::string_view name) const {
    return std::find(reserved_names_.begin(), reserved_names_.end(), name) != reserved_names_.end();
}

namespace {

bool reserved_create_kind(std::string_view kind) {
    constexpr std::array<std::string_view, 7> kinds{
        "rect", "circle", "ellipse", "line", "polygon", "text", "g"};
    return std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
}

}  // namespace

void PluginRuntime::merge(CommandSet& staged, const std::filesystem::path& path) {
    for (const std::string& warning : staged.warnings()) {
        warnings_.push_back(path.filename().string() + ": " + warning);
    }
    for (const CommandRegistration& command : staged.commands()) {
        if (reserved(command.name)) {
            warnings_.push_back(path.filename().string() + ": cannot replace built-in command '" +
                                command.name + "'");
            continue;
        }
        if (commands_.find(command.name) != nullptr) {
            warnings_.push_back(path.filename().string() + ": command '" + command.name +
                                "' was already registered; keeping the first");
            continue;
        }
        if (!commands_.add(command.name, command.help, command.effect, command.execute)) {
            warnings_.push_back(path.filename().string() + ": could not register command '" +
                                command.name + "'");
        }
    }
}

void PluginRuntime::load(const std::filesystem::path& directory) {
    if (loaded_) return;
    loaded_ = true;

#if defined(_WIN32)
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) return;

    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator iterator{directory, error}, end; !error && iterator != end;
         iterator.increment(error)) {
        if (!iterator->is_regular_file(error)) continue;
        const std::string extension = lowercase(iterator->path().extension().string());
        if (extension == ".dll") files.push_back(iterator->path());
    }
    if (error) {
        warnings_.push_back("cannot list plugin directory '" + directory.string() + "': " + error.message());
        return;
    }
    std::sort(files.begin(), files.end(), [](const auto& left, const auto& right) {
        return lowercase(left.filename().string()) < lowercase(right.filename().string());
    });

    for (const std::filesystem::path& path : files) {
        const HMODULE module = LoadLibraryExW(
            path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (module == nullptr) {
            warnings_.push_back(path.filename().string() + ": cannot load DLL (error " +
                                std::to_string(GetLastError()) + ")");
            continue;
        }

        const AbiVersionFunction version = function_pointer<AbiVersionFunction>(module, abi_version_symbol);
        if (version == nullptr) {
            warnings_.push_back(path.filename().string() + ": missing " +
                                std::string{abi_version_symbol});
            FreeLibrary(module);
            continue;
        }
        if (version() != abi_version) {
            warnings_.push_back(path.filename().string() + ": ABI version " +
                                std::to_string(version()) + " does not match host version " +
                                std::to_string(abi_version));
            FreeLibrary(module);
            continue;
        }

        const RegisterFunction register_commands =
            function_pointer<RegisterFunction>(module, register_symbol);
        const RegisterDataFunction register_data =
            function_pointer<RegisterDataFunction>(module, register_data_symbol);
        const RegisterOperationsFunction register_operations =
            function_pointer<RegisterOperationsFunction>(module, register_operations_symbol);
        if (register_commands == nullptr && register_data == nullptr && register_operations == nullptr) {
            warnings_.push_back(path.filename().string() + ": no registration entry point");
            FreeLibrary(module);
            continue;
        }
        CommandSet staged;
        interpreter::DataPluginSet staged_data;
        interpreter::OperationPluginSet staged_operations;
        bool registration_failed = false;
        std::string registration_error;
        try {
            if (register_commands != nullptr) register_commands(staged);
            if (register_data != nullptr) register_data(staged_data);
            if (register_operations != nullptr) register_operations(staged_operations);
        } catch (const std::exception& failure) {
            registration_failed = true;
            registration_error = failure.what();
        } catch (...) {
            registration_failed = true;
            registration_error = "unknown exception";
        }
        if (registration_failed) {
            warnings_.push_back(path.filename().string() + ": registration failed: " +
                                registration_error);
            FreeLibrary(module);
            continue;
        }

        bool invalid_registration = false;
        for (const std::string& warning : staged_data.warnings()) {
            warnings_.push_back(path.filename().string() + ": " + warning);
            invalid_registration = true;
        }
        for (const interpreter::DataRegistration& registration : staged_data.registrations()) {
            if (!valid_plugin_id(registration.plugin_id)) {
                warnings_.push_back(path.filename().string() + ": invalid data plugin id '" +
                                    registration.plugin_id + "'");
                invalid_registration = true;
            }
        }
        for (const std::string& warning : staged_operations.warnings()) {
            warnings_.push_back(path.filename().string() + ": " + warning);
            invalid_registration = true;
        }
        for (const interpreter::OperationRegistration& registration :
             staged_operations.registrations()) {
            if (!valid_plugin_id(registration.plugin_id)) {
                warnings_.push_back(path.filename().string() +
                                    ": invalid operation plugin id '" +
                                    registration.plugin_id + "'");
                invalid_registration = true;
            }
            if (!registration.extension) continue;
            const std::vector<std::string_view> phrase = words_of(registration.extension->phrase);
            if (phrase.empty() || !valid_plugin_id(registration.type_id) ||
                (phrase.front() != "create" && reserved(phrase.front())) ||
                (phrase.front() == "create" && phrase.size() < 2) ||
                (phrase.front() == "create" && phrase.size() >= 2 &&
                 reserved_create_kind(phrase[1]))) {
                warnings_.push_back(path.filename().string() +
                                    ": cannot replace reserved operation phrase '" +
                                    registration.extension->phrase + "'");
                invalid_registration = true;
            }
        }
        if (invalid_registration) {
            FreeLibrary(module);
            continue;
        }

        merge(staged, path);
        const std::size_t interpreter_warnings = interpreter_.warnings().size();
        interpreter_.merge(staged_data, path.filename().string());
        interpreter_.merge(staged_operations, path.filename().string());
        const std::vector<std::string>& merged_warnings = interpreter_.warnings();
        warnings_.insert(warnings_.end(), merged_warnings.begin() + interpreter_warnings,
                         merged_warnings.end());
        modules_.push_back(NativeModule{module});
    }
#else
    static_cast<void>(directory);
#endif
}

bool PluginRuntime::has_command(std::string_view name) const { return commands_.find(name) != nullptr; }

std::string PluginRuntime::help() const {
    if (commands_.commands().empty()) return {};
    std::string text = "  plugins\n";
    for (const CommandRegistration& command : commands_.commands()) {
        text += line(command);
        text += '\n';
    }
    return text;
}

ir::Result PluginRuntime::invoke(ParsedCommandView command) {
    const CommandRegistration* registration = commands_.find(command.name());
    if (registration == nullptr) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "unknown-command",
                        "unknown plugin command: " + std::string{command.name()}}};
    }

    Session session{interpreter_};
    try {
        return registration->execute(command, session);
    } catch (const std::exception& failure) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{registration->name, "exception",
                        std::string{"command failed: "} + failure.what()}};
    } catch (...) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{registration->name, "exception", "command failed"}};
    }
}

std::filesystem::path PluginRuntime::executable_plugins_directory() {
#if defined(_WIN32)
    std::vector<wchar_t> buffer(1024);
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1) {
            return std::filesystem::path{std::wstring{buffer.data(), length}}.parent_path() / "plugins";
        }
        buffer.resize(buffer.size() * 2);
    }
#else
    return std::filesystem::current_path() / "plugins";
#endif
}

}  // namespace svg_editor::plugin
