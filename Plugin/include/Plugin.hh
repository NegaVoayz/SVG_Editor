#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "InterpreterApi.hh"

// The public boundary between the editor and a command DLL. Plugins are built with the
// host's C++23 toolchain; the ABI version makes a stale protocol header fail before the
// host calls into a layout it does not understand.
namespace svg_editor::plugin {

inline constexpr std::uint32_t abi_version = 14;
inline constexpr std::string_view abi_version_symbol =
    "svg_editor_plugin_abi_version";
inline constexpr std::string_view register_symbol =
    "svg_editor_register_commands";
inline constexpr std::string_view register_data_symbol =
    "svg_editor_register_data";
inline constexpr std::string_view register_operations_symbol =
    "svg_editor_register_operations";
inline constexpr std::string_view register_briefs_symbol =
    "svg_editor_register_briefs";
inline constexpr std::string_view manifest_symbol =
    "svg_editor_plugin_manifest";

using ParsedCommandView = interpreter::ParsedCommandView;
using CommandOutput = interpreter::CommandOutput;
using CommandResult = interpreter::CommandResult;
using UserCommandHandler = interpreter::UserCommandHandler;

enum class EffectHint {
    Reads,
    MayChange,
};

struct CommandRegistration {
    std::string name;
    std::string help;
    EffectHint effect = EffectHint::Reads;
    UserCommandHandler execute;
    bool builtin = false;
};

// A native module's declared contribution surface. Configuration loading compares
// these lists with the callbacks it actually stages before publishing the batch.
struct PluginManifest {
    std::string_view name;
    std::span<const std::string_view> shapes;
    std::span<const std::string_view> commands;
    std::span<const std::string_view> decorators;
    std::span<const std::string_view> attributes;
};

struct RegistrationStringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

class CommandSet {
public:
    [[nodiscard]] bool add(std::string name, std::string help,
                           UserCommandHandler execute,
                           bool builtin = false) {
        if (std::visit([](const auto& callback) { return callback == nullptr; },
                       execute)) {
            warnings_.push_back("command registration has no handler");
            return false;
        }
        if (!valid_phrase(name)) {
            warnings_.push_back("invalid command name: " + name);
            return false;
        }
        if (find(name) != nullptr) {
            warnings_.push_back("duplicate command: " + name);
            return false;
        }
        const EffectHint effect =
            std::holds_alternative<interpreter::UserReadFn>(execute)
                ? EffectHint::Reads
                : EffectHint::MayChange;
        command_indices_.emplace(name, commands_.size());
        commands_.push_back(CommandRegistration{std::move(name), std::move(help),
                                                effect, std::move(execute),
                                                builtin});
        return true;
    }

    [[nodiscard]] const CommandRegistration* find(std::string_view name) const {
        const auto found = command_indices_.find(name);
        return found == command_indices_.end() ? nullptr : &commands_[found->second];
    }

    [[nodiscard]] const CommandRegistration* find(
        std::span<const std::string> words) const {
        for (std::size_t count = words.size(); count != 0; --count) {
            std::string phrase;
            for (std::size_t index = 0; index < count; ++index) {
                if (index != 0) phrase.push_back(' ');
                phrase += words[index];
            }
            if (const CommandRegistration* command = find(phrase)) return command;
        }
        return nullptr;
    }

    [[nodiscard]] std::span<const CommandRegistration> commands() const {
        return commands_;
    }
    [[nodiscard]] const std::vector<std::string>& warnings() const {
        return warnings_;
    }

private:
    static bool valid_phrase(std::string_view phrase) {
        return !phrase.empty() && phrase.front() != ' ' &&
               phrase.back() != ' ' &&
               phrase.find("  ") == std::string_view::npos &&
               phrase.find_first_of("\t\r\n") == std::string_view::npos;
    }

    std::vector<CommandRegistration> commands_;
    std::unordered_map<std::string, std::size_t, RegistrationStringHash,
                       std::equal_to<>>
        command_indices_;
    std::vector<std::string> warnings_;
};

using AbiVersionFunction = std::uint32_t (*)();
using RegisterFunction = void (*)(CommandSet&);
using RegisterDataFunction = void (*)(interpreter::DataPluginSet&);
using RegisterOperationsFunction = void (*)(interpreter::OperationPluginSet&);
using RegisterBriefsFunction = void (*)(interpreter::BriefPluginSet&);
using ManifestFunction = const PluginManifest* (*)();

}  // namespace svg_editor::plugin

#if defined(_WIN32)
#define SVG_EDITOR_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#define SVG_EDITOR_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif
