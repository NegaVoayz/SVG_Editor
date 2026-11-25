#include "PluginRuntime.hh"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Document.hh"
#include "Planner.hh"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace svg_editor::plugin {

namespace {

class Session final : public PluginSession {
public:
    Session(Document& document, Planner& planner) : document_(document), planner_(planner) {}

    bool has_document() const override { return document_.has_document(); }
    Id root() const override { return document_.root(); }
    std::optional<Node> node(Id id) const override { return document_.node(id); }
    bool has_node(Id id) const override { return document_.has_node(id); }
    std::vector<Id> children(Id parent) const override { return document_.children(parent); }
    std::optional<Id> parent(Id node) const override { return document_.parent(node); }
    std::optional<Id> find(std::string_view svg_id) const override { return document_.find(svg_id); }
    Transform transform(Id node) const override { return document_.transform(node); }
    std::size_t element_count() const override { return document_.element_count(); }
    Outcome dispatch(const Intent& intent) override { return planner_.dispatch(intent); }
    Outcome apply(std::span<const TreeChangeIntent> intents, std::string summary) override {
        return planner_.dispatch_batch(intents, std::move(summary));
    }

private:
    Document& document_;
    Planner& planner_;
};

std::string lowercase(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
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

PluginRuntime::PluginRuntime(Document& document, Planner& planner,
                             interpreter::Interpreter& interpreter,
                             std::span<const std::string_view> reserved_names)
    : document_(document), planner_(planner), interpreter_(interpreter) {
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
        try {
            if (register_commands != nullptr) register_commands(staged);
            if (register_data != nullptr) register_data(staged_data);
            if (register_operations != nullptr) register_operations(staged_operations);
        } catch (const std::exception& failure) {
            warnings_.push_back(path.filename().string() + ": registration failed: " + failure.what());
            FreeLibrary(module);
            continue;
        } catch (...) {
            warnings_.push_back(path.filename().string() + ": registration failed");
            FreeLibrary(module);
            continue;
        }

        merge(staged, path);
        interpreter_.merge(staged_data, path.filename().string());
        interpreter_.merge(staged_operations, path.filename().string());
        modules_.push_back(NativeModule{module});
    }
#else
    static_cast<void>(directory);
#endif
}

bool PluginRuntime::has_command(std::string_view name) const { return commands_.find(name) != nullptr; }

bool PluginRuntime::has_create_box() const { return interpreter_.has_create_box(); }

std::string PluginRuntime::help() const {
    if (commands_.commands().empty()) return {};
    std::string text = "  plugins\n";
    for (const CommandRegistration& command : commands_.commands()) {
        text += line(command);
        text += '\n';
    }
    return text;
}

Outcome PluginRuntime::invoke(ParsedCommandView command) {
    const CommandRegistration* registration = commands_.find(command.name());
    if (registration == nullptr) {
        return refused(Kind::Unknown,
                       fault::PluginError{"", "unknown plugin command: " + std::string{command.name()}});
    }

    Session session{document_, planner_};
    try {
        return registration->execute(command, session);
    } catch (const std::exception& failure) {
        return refused(Kind::Unknown,
                       fault::PluginError{registration->name, std::string{"command failed: "} + failure.what()});
    } catch (...) {
        return refused(Kind::Unknown, fault::PluginError{registration->name, "command failed"});
    }
}

interpreter::Result PluginRuntime::invoke(const operation::CreateBox& box) {
    return interpreter_.dispatch(operation::Operation{box});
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
