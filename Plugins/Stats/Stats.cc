#include <array>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "Plugin.hh"
#include "Read.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::plugin;

constexpr std::string_view plugin_id = "svg-editor.stats";
constexpr std::array commands{
    std::string_view{"stats"},
};
constexpr PluginManifest manifest{plugin_id, {}, commands, {}, {}};

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;
using StringSet = std::unordered_set<std::string_view, StringHash, std::equal_to<>>;

const std::array kinds{
    std::string_view{"rect"},
    std::string_view{"circle"},
    std::string_view{"ellipse"},
    std::string_view{"line"},
    std::string_view{"polygon"},
    std::string_view{"text"},
    std::string_view{"tspan"},
    std::string_view{"textPath"},
};

const StringMap<std::size_t>& kind_indices() {
    static const StringMap<std::size_t> values = [] {
        StringMap<std::size_t> result;
        for (std::size_t index = 0; index < kinds.size(); ++index) {
            result.emplace(kinds[index], index);
        }
        return result;
    }();
    return values;
}

const StringSet& container_kinds() {
    static const StringSet values{"g", "defs", "symbol", "switch", "svg"};
    return values;
}

struct Counts {
    std::array<std::size_t, kinds.size()> by_kind{};
    std::size_t total = 0;
    std::size_t containers = 0;
};

void add_kind(Counts& counts, std::string_view name) {
    const auto index = kind_indices().find(name);
    if (index == kind_indices().end()) return;
    ++counts.by_kind[index->second];
    ++counts.total;
}

void count_row(Counts& counts, const ir::TreeRow& row) {
    if (row.depth == 0) return;
    if (container_kinds().contains(row.entity.display_name)) {
        ++counts.containers;
        return;
    }
    add_kind(counts, row.entity.display_name);
}

void append_kind(std::string& text, std::string_view name, std::size_t count) {
    if (count == 0) return;
    if (!text.empty()) text += "  ";
    text += name;
    text += ": ";
    text += std::to_string(count);
}

std::string kind_counts_text(const Counts& counts) {
    std::string text;
    for (std::size_t index = 0; index < kinds.size(); ++index) {
        append_kind(text, kinds[index], counts.by_kind[index]);
    }
    return text;
}

std::string stats_text(const ir::TreeView& tree) {
    Counts counts;
    for (const ir::TreeRow& row : tree.rows) count_row(counts, row);
    std::string text = kind_counts_text(counts);
    if (!text.empty()) text += "  ";
    text += "(total " + std::to_string(counts.total) + ", containers " +
            std::to_string(counts.containers) + ")";
    return text;
}

ir::Result stats_problem(std::string message) {
    return ir::Result{ir::ResultKind::Unknown,
                      ir::Failure{"stats", "internal", std::move(message)}};
}

const ir::TreeView* projected_tree(const ir::Result& tree) {
    const auto* view = std::get_if<ir::View>(&tree.result);
    return view == nullptr ? nullptr : std::get_if<ir::TreeView>(view);
}

CommandResult stats_with_tree(const ir::Result& tree) {
    if (!tree.ok()) return tree;
    const ir::TreeView* view = projected_tree(tree);
    if (view == nullptr) {
        return stats_problem("tree query returned the wrong view");
    }
    return CommandOutput{stats_text(*view)};
}

CommandResult stats(ParsedCommandView command, ir::ReadFlow& flow) {
    if (!command.arguments().empty()) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"stats", "usage", "stats takes no operands"}};
    }
    return stats_with_tree(ir::read_tree(flow));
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
    if (!commands.add("stats", "count elements by kind", &stats)) {
        throw std::runtime_error("could not register stats");
    }
}
