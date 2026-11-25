#include <cstdint>

#include "Plugin.hh"

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() { return 999; }

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(svg_editor::plugin::CommandSet&) {}
