#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Plugin.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::plugin;

struct KindCount {
    std::string_view name;
    std::size_t count = 0;
};

std::string stats_text(PluginSession& session) {
    std::array<KindCount, 8> kinds{{
        {"rect", 0},
        {"circle", 0},
        {"ellipse", 0},
        {"line", 0},
        {"polygon", 0},
        {"text", 0},
        {"tspan", 0},
        {"textPath", 0},
    }};
    std::size_t total = 0;
    std::size_t containers = 0;

    const ir::TreeView tree = session.tree();
    for (const ir::TreeRow& row : tree.rows) {
        if (row.depth == 0) continue;
        if (row.entity.display_name == "g" || row.entity.display_name == "defs" ||
            row.entity.display_name == "symbol" || row.entity.display_name == "switch" ||
            row.entity.display_name == "svg") {
            ++containers;
            continue;
        }
        for (KindCount& kind : kinds) {
            if (kind.name == row.entity.display_name) {
                ++kind.count;
                ++total;
                break;
            }
        }
    }

    std::string text;
    for (const KindCount& kind : kinds) {
        if (kind.count == 0) continue;
        if (!text.empty()) text += "  ";
        text += kind.name;
        text += ": ";
        text += std::to_string(kind.count);
    }
    if (!text.empty()) text += "  ";
    text += "(total " + std::to_string(total) + ", containers " +
            std::to_string(containers) + ")";
    return text;
}

ir::Result stats(ParsedCommandView command, PluginSession& session) {
    if (!command.arguments().empty()) {
        return ir::Result{
            ir::ResultKind::View,
            ir::Failure{"stats", "usage", "stats takes no operands"}};
    }
    if (!session.has_document()) {
        return ir::Result{
            ir::ResultKind::View,
            ir::Failure{"", "no-document",
                        "no document. use 'init' or 'read' first"}};
    }
    return ir::Result{
        ir::ResultKind::View,
        ir::View{ir::TextValue{stats_text(session)}}};
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("stats", "count elements by kind", EffectHint::Reads, &stats)) {
        throw std::runtime_error("could not register stats");
    }
}
