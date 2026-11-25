#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Intent.hh"
#include "InterpreterApi.hh"
#include "Operation.hh"
#include "Outcome.hh"
#include "SVGNode.hh"

// The public boundary between the editor and a command DLL. Plugins are built with the
// host's C++23 toolchain; the ABI version makes a stale protocol header fail before the
// host calls into a layout it does not understand.
namespace svg_editor::plugin {

inline constexpr std::uint32_t abi_version = 2;
inline constexpr std::string_view abi_version_symbol = "svg_editor_plugin_abi_version";
inline constexpr std::string_view register_symbol = "svg_editor_register_commands";
inline constexpr std::string_view register_data_symbol = "svg_editor_register_data";
inline constexpr std::string_view register_operations_symbol =
    "svg_editor_register_operations";

enum class EffectHint {
    Reads,
    MayChange,
};

// The command name remains the first word. This is deliberately a view: plugins can read
// every token without taking ownership of the parser's storage.
struct ParsedCommandView {
    std::span<const std::string> words;

    [[nodiscard]] std::string_view name() const {
        return words.empty() ? std::string_view{} : std::string_view{words.front()};
    }

    [[nodiscard]] std::span<const std::string> arguments() const {
        return words.empty() ? std::span<const std::string>{} : words.subspan(1);
    }
};

// The host owns this object and destroys it only after the plugin call returns. Read
// methods see the current document; dispatch() answers one complete built-in-style
// Intent; apply() publishes a sequence of tree edits as one MVCC commit and one history
// entry.
class PluginSession {
public:
    virtual ~PluginSession() = default;

    [[nodiscard]] virtual bool has_document() const = 0;
    [[nodiscard]] virtual Id root() const = 0;
    [[nodiscard]] virtual std::optional<Node> node(Id id) const = 0;
    [[nodiscard]] virtual bool has_node(Id id) const = 0;
    [[nodiscard]] virtual std::vector<Id> children(Id parent) const = 0;
    [[nodiscard]] virtual std::optional<Id> parent(Id node) const = 0;
    [[nodiscard]] virtual std::optional<Id> find(std::string_view svg_id) const = 0;
    [[nodiscard]] virtual Transform transform(Id node) const = 0;
    [[nodiscard]] virtual std::size_t element_count() const = 0;

    virtual Outcome dispatch(const Intent& intent) = 0;
    virtual Outcome apply(std::span<const TreeChangeIntent> intents, std::string summary) = 0;
};

using CommandFunction = Outcome (*)(ParsedCommandView command, PluginSession& session);

struct CommandRegistration {
    std::string name;
    std::string help;
    EffectHint effect = EffectHint::Reads;
    CommandFunction execute = nullptr;
};

// Registration is first-wins within one set. The host stages one set per DLL and merges
// only after its register function returns successfully, so even a throwing plugin cannot
// leave half a registry behind.
class CommandSet {
public:
    [[nodiscard]] bool add(std::string name, std::string help, EffectHint effect, CommandFunction execute) {
        if (execute == nullptr) {
            warnings_.push_back("command registration has no handler");
            return false;
        }
        if (name.empty() || name.find_first_of(" \t\r\n") != std::string::npos) {
            warnings_.push_back("invalid command name: " + name);
            return false;
        }
        if (find(name) != nullptr) {
            warnings_.push_back("duplicate plugin command: " + name);
            return false;
        }
        commands_.push_back(CommandRegistration{std::move(name), std::move(help), effect, execute});
        return true;
    }

    [[nodiscard]] const CommandRegistration* find(std::string_view name) const {
        for (const CommandRegistration& command : commands_) {
            if (command.name == name) return &command;
        }
        return nullptr;
    }

    [[nodiscard]] std::span<const CommandRegistration> commands() const { return commands_; }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }

private:
    std::vector<CommandRegistration> commands_;
    std::vector<std::string> warnings_;
};

using AbiVersionFunction = std::uint32_t (*)();
using RegisterFunction = void (*)(CommandSet&);
using RegisterDataFunction = void (*)(interpreter::DataPluginSet&);
using RegisterOperationsFunction = void (*)(interpreter::OperationPluginSet&);

}  // namespace svg_editor::plugin

#if defined(_WIN32)
#define SVG_EDITOR_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#define SVG_EDITOR_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif
