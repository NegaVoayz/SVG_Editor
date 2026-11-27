#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Plugin.hh"
#include "Interpreter.hh"

namespace svg_editor::plugin {

// Owns loaded modules and the merged plugin registry for one editor session. Modules stay
// loaded until the runtime is destroyed; there is no hot reload.
class PluginRuntime {
public:
    PluginRuntime(interpreter::Interpreter& interpreter,
                  std::span<const std::string_view> reserved_names);
    ~PluginRuntime();

    PluginRuntime(const PluginRuntime&) = delete;
    PluginRuntime& operator=(const PluginRuntime&) = delete;
    PluginRuntime(PluginRuntime&&) = delete;
    PluginRuntime& operator=(PluginRuntime&&) = delete;

    // Missing directories are normal. Every rejected DLL or registration is recorded in
    // warnings() and leaves the remaining plugins usable.
    void load(const std::filesystem::path& directory);
    // Configuration loading is one atomic batch: any missing, disabled dependency,
    // rejected manifest, or failed registration leaves the runtime unchanged.
    [[nodiscard]] bool load_config(const std::filesystem::path& path);

    [[nodiscard]] bool has_command(std::string_view name) const;
    [[nodiscard]] std::string add_builtin(std::string name,
                                          interpreter::UserCommandHandler handler);
    [[nodiscard]] const CommandSet& commands() const { return commands_; }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] std::string help() const;

    CommandResult invoke(ParsedCommandView command);

    [[nodiscard]] static std::filesystem::path executable_plugins_directory();

private:
    struct NativeModule {
        void* handle = nullptr;
    };

    [[nodiscard]] bool reserved(std::string_view name) const;
    bool load_module(const std::filesystem::path& path, bool require_manifest);
    void unload_modules_after(std::size_t count) noexcept;
    bool load_registrations(RegisterFunction register_commands,
                            RegisterDataFunction register_data,
                            RegisterOperationsFunction register_operations,
                            RegisterBriefsFunction register_briefs,
                            ManifestFunction manifest,
                            bool require_manifest,
                            const std::filesystem::path& path);

    interpreter::Interpreter& interpreter_;
    std::vector<std::string> reserved_names_;
    CommandSet commands_;
    std::vector<std::string> warnings_;
    std::vector<NativeModule> modules_;
    bool loaded_ = false;
};

}  // namespace svg_editor::plugin
