#include <array>
#include <cstdint>
#include <expected>
#include <stdexcept>
#include <string_view>

#include "Plugin.hh"

namespace {

using namespace svg_editor;

constexpr std::array declared_commands{
    std::string_view{"declared"},
};
constexpr plugin::PluginManifest manifest{
    std::string_view{"fixture.mismatch"}, {}, declared_commands, {}, {}};

std::expected<ir::Operation, ir::Failure> trigger(
    plugin::ParsedCommandView) {
    return ir::Operation{ir::Show{}};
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
    if (!commands.add("actual", "mismatch fixture", &trigger)) {
        throw std::runtime_error("could not register mismatch fixture");
    }
}
