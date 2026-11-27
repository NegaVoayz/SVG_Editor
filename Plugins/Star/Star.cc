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

bool changed(ReadIntentFlow& flow, NodeRef node) {
    const Outcome outcome = flow.execute(ReadIntent{HasChanged{node}});
    if (!outcome.ok()) return false;
    const auto* view = std::get_if<ChangeView>(&outcome.view());
    return view != nullptr && view->changed;
}

std::generator<std::string> modified_star(const ir::Entity& entity,
                                          ReadIntentFlow& flow) {
    if (changed(flow, NodeRef{SvgIdRef{entity.id}})) {
        co_yield "*";
        co_return;
    }

    const Outcome children = flow.execute(
        ReadIntent{ShowChildren{NodeRef{SvgIdRef{entity.id}}}});
    if (!children.ok()) co_return;
    const auto* view = std::get_if<ChildrenView>(&children.view());
    if (view == nullptr) co_return;
    for (const ChildView& child : view->children) {
        if (changed(flow, NodeRef{HandleRef{child.node}})) {
            co_yield "*";
            co_return;
        }
    }
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    svg_editor::interpreter::BriefPluginSet& briefs) {
    if (!briefs.add(BriefRegistration{
            std::string{plugin_id}, std::string{}, &modified_star})) {
        throw std::runtime_error("could not register modified-star");
    }
}
