#include "Presentation.hh"

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <variant>

#include "BasicType.hh"
#include "Visitor.hh"

namespace svg_editor::interpreter::detail {

std::string_view refusal_code(const Refusal& refusal) {
    static constexpr std::array<std::string_view, 45> codes{
        "no-document",
        "missing-shape",
        "missing-container",
        "not-container",
        "duplicate-id",
        "invalid-id",
        "reserved-id",
        "duplicate-group-member",
        "unknown-attribute",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "refused",
        "plugin",
    };
    return codes[refusal.index()];
}

std::string refusal_plugin(const Refusal& refusal) {
    const auto* plugin = std::get_if<fault::PluginError>(&refusal);
    return plugin == nullptr ? std::string{} : plugin->plugin;
}

}  // namespace svg_editor::interpreter::detail
