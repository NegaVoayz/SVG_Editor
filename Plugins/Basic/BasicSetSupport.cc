#include "BasicSetSupport.hh"

#include "../Common/StructuralIntent.hh"

namespace svg_editor::basic_plugin {

std::optional<TreeIntent> structural_intent(const ir::Operation& operation) {
    return plugin_detail::structural_intent(operation);
}

}  // namespace svg_editor::basic_plugin
