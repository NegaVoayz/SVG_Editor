#include <array>
#include <cstdint>
#include <expected>
#include <stdexcept>
#include <string_view>

#include "Plugin.hh"

namespace {

using namespace svg_editor;

constexpr std::string_view plugin_id = "svg-editor.directory";
constexpr std::array commands{
    std::string_view{"dir"},
};
constexpr plugin::PluginManifest manifest{
    plugin_id, {}, commands, {}, {}};

std::expected<ir::Operation, ir::Failure> list_directory(
    plugin::ParsedCommandView command) {
    if (!command.arguments().empty()) {
        return std::unexpected(
            ir::Failure{std::string{plugin_id}, "usage",
                        "dir takes no arguments"});
    }
    return ir::Operation{ir::ListDirectory{}};
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT const svg_editor::plugin::PluginManifest*
svg_editor_plugin_manifest() {
    return &manifest;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("dir", "list the current directory", &list_directory)) {
        throw std::runtime_error("could not register dir");
    }
}
