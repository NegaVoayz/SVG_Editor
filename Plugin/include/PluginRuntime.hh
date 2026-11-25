#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Plugin.hh"
#include "Interpreter.hh"

class Document;
class Planner;

namespace svg_editor::plugin {

// Owns loaded modules and the merged plugin registry for one editor session. Modules stay
// loaded until the runtime is destroyed; there is no hot reload.
class PluginRuntime {
public:
    PluginRuntime(Document& document, Planner& planner, interpreter::Interpreter& interpreter,
                  std::span<const std::string_view> reserved_names);
    ~PluginRuntime();

    PluginRuntime(const PluginRuntime&) = delete;
    PluginRuntime& operator=(const PluginRuntime&) = delete;
    PluginRuntime(PluginRuntime&&) = delete;
    PluginRuntime& operator=(PluginRuntime&&) = delete;

    // Missing directories are normal. Every rejected DLL or registration is recorded in
    // warnings() and leaves the remaining plugins usable.
    void load(const std::filesystem::path& directory);

    [[nodiscard]] bool has_command(std::string_view name) const;
    [[nodiscard]] bool has_create_box() const;
    [[nodiscard]] const CommandSet& commands() const { return commands_; }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] std::string help() const;

    Outcome invoke(ParsedCommandView command);
    interpreter::Result invoke(const operation::CreateBox& operation);

    [[nodiscard]] static std::filesystem::path executable_plugins_directory();

private:
    struct NativeModule {
        void* handle = nullptr;
    };

    [[nodiscard]] bool reserved(std::string_view name) const;
    void merge(CommandSet& staged, const std::filesystem::path& path);

    Document& document_;
    Planner& planner_;
    interpreter::Interpreter& interpreter_;
    std::vector<std::string> reserved_names_;
    CommandSet commands_;
    std::vector<std::string> warnings_;
    std::vector<NativeModule> modules_;
    bool loaded_ = false;
};

}  // namespace svg_editor::plugin
