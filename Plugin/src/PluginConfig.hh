#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace svg_editor::plugin::detail {

struct PluginConfigEntry {
    std::string module;
    bool enabled = true;
};

[[nodiscard]] std::expected<std::vector<PluginConfigEntry>, std::string>
read_plugin_config(const std::filesystem::path& path);

}  // namespace svg_editor::plugin::detail
