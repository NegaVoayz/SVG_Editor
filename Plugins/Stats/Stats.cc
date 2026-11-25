#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "ElementName.hh"
#include "Outcome.hh"
#include "Plugin.hh"

namespace {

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

    std::vector<Id> pending;
    for (const Id child : session.children(session.root())) pending.push_back(child);
    while (!pending.empty()) {
        const Id current = pending.back();
        pending.pop_back();
        const std::optional<Node> payload = session.node(current);
        if (!payload || std::holds_alternative<PlainText>(*payload)) continue;

        const SVGNode& element = std::get<SVGNode>(*payload);
        for (const Id child : session.children(current)) pending.push_back(child);

        if (std::holds_alternative<Container>(element.data)) {
            ++containers;
            continue;
        }

        const std::string_view name = element_name(element);
        for (KindCount& kind : kinds) {
            if (kind.name == name) {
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
    text += "(total ";
    text += std::to_string(total);
    text += ", containers ";
    text += std::to_string(containers);
    text += ")";
    return text;
}

Outcome stats(ParsedCommandView command, PluginSession& session) {
    if (!command.arguments().empty()) {
        return refused(Kind::View, fault::PluginError{"stats", "stats takes no operands"});
    }
    if (!session.has_document()) return no_document(Kind::View);
    return viewed(Kind::View, View{PluginText{stats_text(session)}});
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("stats", "count elements by kind", svg_editor::plugin::EffectHint::Reads, &stats)) {
        throw std::runtime_error("could not register stats");
    }
}
