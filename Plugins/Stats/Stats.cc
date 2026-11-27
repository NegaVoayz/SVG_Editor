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

std::string stats_text(const ir::TreeView& tree) {
    std::array<std::size_t, kinds.size()> counts{};
    std::size_t total = 0;
    std::size_t container_count = 0;

    for (const ir::TreeRow& row : tree.rows) {
        if (row.depth == 0) continue;
        if (container_kinds().contains(row.entity.display_name)) {
            ++container_count;
            continue;
        }
        const auto index = kind_indices().find(row.entity.display_name);
        if (index == kind_indices().end()) continue;
        ++counts[index->second];
        ++total;
    }

    std::string text;
    for (std::size_t index = 0; index < kinds.size(); ++index) {
        if (counts[index] == 0) continue;
        if (!text.empty()) text += "  ";
        text += kinds[index];
        text += ": ";
        text += std::to_string(counts[index]);
    }
    if (!text.empty()) text += "  ";
    text += "(total " + std::to_string(total) + ", containers " +
            std::to_string(container_count) + ")";
    return text;
}

CommandResult stats(ParsedCommandView command, ir::ReadFlow& flow) {
    if (!command.arguments().empty()) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"stats", "usage", "stats takes no operands"}};
    }
    const ir::Result tree = ir::read_tree(flow);
    if (!tree.ok()) return tree;
    const auto* view = std::get_if<ir::View>(&tree.result);
    if (view == nullptr) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"stats", "internal", "tree query returned no view"}};
    }
    const auto* tree_view = std::get_if<ir::TreeView>(view);
    if (tree_view == nullptr) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"stats", "internal", "tree query returned the wrong view"}};
    }
    return CommandOutput{stats_text(*tree_view)};
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("stats", "count elements by kind", &stats)) {
        throw std::runtime_error("could not register stats");
    }
}
