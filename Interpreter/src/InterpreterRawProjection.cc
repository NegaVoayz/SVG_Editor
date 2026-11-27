#include "Interpreter.hh"

#include <optional>
#include <utility>
#include <variant>

namespace svg_editor::interpreter {

ir::NodeView Interpreter::project_raw_show(Id node) {
    ir::NodeView view;
    view.entity = standard_projection(node);
    if (const std::optional<Id> parent = planner_.parent(node)) {
        view.parent = standard_projection(*parent);
    }
    return view;
}

ir::ChildrenView Interpreter::project_raw_children(Id node) {
    ir::ChildrenView view;
    view.parent = standard_projection(node);
    for (const Id child : backend_children(node)) {
        const std::optional<Node> payload = planner_.node(child);
        if (payload && std::holds_alternative<SVGNode>(*payload)) {
            view.children.push_back(standard_projection(child, *payload));
        }
    }
    return view;
}

}  // namespace svg_editor::interpreter
