#include "Read.hh"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace svg_editor::ir {

namespace {

Result failure(std::string code, std::string message) {
    return Result{ResultKind::Unknown,
                  Failure{"", std::move(code), std::move(message)}};
}

const View* view_of(const Result& result) {
    return std::get_if<View>(&result.result);
}

const NodeView* node_view_of(const Result& result) {
    const View* view = view_of(result);
    return view == nullptr ? nullptr : std::get_if<NodeView>(view);
}

const BriefView* brief_view_of(const Result& result) {
    const View* view = view_of(result);
    return view == nullptr ? nullptr : std::get_if<BriefView>(view);
}

const ChildrenView* children_view_of(const Result& result) {
    const View* view = view_of(result);
    return view == nullptr ? nullptr : std::get_if<ChildrenView>(view);
}

Result read_brief(ReadFlow& flow, const EntityRef& node, bool raw,
                  std::string& text) {
    Result result = flow.execute(Brief{node, raw});
    if (!result.ok()) return result;
    const BriefView* brief = brief_view_of(result);
    if (brief == nullptr) {
        return failure("internal", "brief query returned the wrong view");
    }
    text = brief->text;
    return result;
}

Result append_children(ReadFlow& flow, const EntityRef& parent, bool raw,
                       std::size_t depth, std::vector<TreeRow>& rows);

// Returns the failure that stopped the child, or nullopt once the child and everything
// under it has been appended.
std::optional<Result> append_child_row(ReadFlow& flow, const Entity& child, bool raw,
                                       std::size_t depth, bool last,
                                       std::vector<TreeRow>& rows) {
    std::string text;
    Result brief = read_brief(flow, EntityRef::named(child.id), raw, text);
    if (!brief.ok()) return brief;
    rows.push_back(TreeRow{depth, last, child, std::move(text)});
    Result descendants =
        append_children(flow, EntityRef::named(child.id), raw, depth + 1, rows);
    return descendants.ok() ? std::nullopt
                            : std::optional<Result>{descendants};
}

std::optional<Result> append_each_child(ReadFlow& flow,
                                        const ChildrenView& children, bool raw,
                                        std::size_t depth,
                                        std::vector<TreeRow>& rows) {
    for (std::size_t index = 0; index < children.children.size(); ++index) {
        const Entity& child = children.children[index];
        const bool last = index + 1 == children.children.size();
        if (std::optional<Result> failed =
                append_child_row(flow, child, raw, depth, last, rows)) {
            return failed;
        }
    }
    return std::nullopt;
}

Result append_children(ReadFlow& flow, const EntityRef& parent, bool raw,
                       std::size_t depth, std::vector<TreeRow>& rows) {
    Result result = flow.execute(ShowChildren{parent, raw});
    if (!result.ok()) return result;
    const ChildrenView* children = children_view_of(result);
    if (children == nullptr) {
        return failure("internal", "children query returned the wrong view");
    }
    return append_each_child(flow, *children, raw, depth, rows)
        .value_or(std::move(result));
}

Result node_and_brief(ReadFlow& flow, const EntityRef& node,
                      const NodeView& view) {
    NodeView output = view;
    Result brief = read_brief(flow, node, false, output.brief);
    if (!brief.ok()) return brief;
    return Result{ResultKind::View, View{std::move(output)}};
}

Result tree_of(ReadFlow& flow, const EntityRef& root, const NodeView& view) {
    std::string brief_text;
    Result brief = read_brief(flow, root, true, brief_text);
    if (!brief.ok()) return brief;

    TreeView tree;
    tree.rows.push_back(TreeRow{0, true, view.entity, std::move(brief_text)});
    Result children = append_children(flow, root, true, 1, tree.rows);
    if (!children.ok()) return children;
    return Result{ResultKind::View, View{std::move(tree)}};
}

}  // namespace

Result read_node(ReadFlow& flow, EntityRef node) {
    Result shown = flow.execute(Show{node});
    if (!shown.ok()) return shown;
    const NodeView* view = node_view_of(shown);
    if (view == nullptr) {
        return failure("internal", "show query returned the wrong view");
    }
    return node_and_brief(flow, node, *view);
}

Result read_tree(ReadFlow& flow, EntityRef root) {
    Result shown = flow.execute(Show{root, true});
    if (!shown.ok()) return shown;
    const NodeView* view = node_view_of(shown);
    if (view == nullptr) {
        return failure("internal", "show query returned the wrong view");
    }
    return tree_of(flow, root, *view);
}

}  // namespace svg_editor::ir
