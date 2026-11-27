#include <array>
#include <cstdint>
#include <generator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

#include "InterpreterApi.hh"
#include "Plugin.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::interpreter;

constexpr std::string_view plugin_id = "svg-editor.modified-star";
constexpr std::array decorators{
    plugin_id,
};
constexpr plugin::PluginManifest manifest{
    plugin_id, {}, {}, decorators, {}};

bool changed(ReadIntentFlow& flow, NodeRef node) {
    const Outcome outcome = flow.execute(HasChanged{node});
    if (!outcome.ok()) return false;
    const auto* view = std::get_if<ChangeView>(&outcome.view());
    return view != nullptr && view->changed;
}

std::optional<ChildrenView> children_of(ReadIntentFlow& flow,
                                       std::string_view id) {
    const Outcome children = flow.execute(ShowChildren{NodeRef{SvgIdRef{
        std::string{id}}}});
    if (!children.ok()) return std::nullopt;
    const auto* view = std::get_if<ChildrenView>(&children.view());
    if (view == nullptr) return std::nullopt;
    return *view;
}

bool any_child_changed(ReadIntentFlow& flow, const ChildrenView& view) {
    for (const ChildView& child : view.children) {
        if (changed(flow, NodeRef{HandleRef{child.node}})) return true;
    }
    return false;
}

bool descendant_changed(ReadIntentFlow& flow, std::string_view id) {
    const std::optional<ChildrenView> children = children_of(flow, id);
    if (!children) return false;
    return any_child_changed(flow, *children);
}

std::generator<std::string> modified_star(const ir::Entity& entity,
                                          ReadIntentFlow& flow) {
    if (changed(flow, NodeRef{SvgIdRef{entity.id}})) {
        co_yield "*";
        co_return;
    }

    if (descendant_changed(flow, entity.id)) {
        co_yield "*";
    }
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT const svg_editor::plugin::PluginManifest*
svg_editor_plugin_manifest() {
    return &manifest;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    svg_editor::interpreter::BriefPluginSet& briefs) {
    if (!briefs.add(BriefRegistration{
            std::string{plugin_id}, std::string{}, &modified_star})) {
        throw std::runtime_error("could not register modified-star");
    }
}
