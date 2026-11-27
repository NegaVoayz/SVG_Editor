#include "Editor.hh"

#include <utility>
#include <vector>

bool Editor::has_document() const { return document_.has_document(); }

Id Editor::root() const {
    return active_transaction_ ? active_transaction_->root() : document_.root();
}

std::optional<Node> Editor::view_node(Id id) const { return node(id); }
std::generator<Id> Editor::view_children(Id parent) const {
    return children(parent);
}
std::optional<Id> Editor::view_parent(Id node) const { return parent(node); }
std::optional<Id> Editor::view_find(std::string_view svg_id) const {
    return find(svg_id);
}

Transform Editor::view_transform(Id id) const {
    const std::optional<Node> payload = node(id);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return {};
    return std::get<SVGNode>(*payload).transform_attr.transform;
}

std::size_t Editor::view_element_count() const {
    if (!has_document()) return 0;
    std::size_t count = 0;
    std::vector<Id> pending{root()};
    while (!pending.empty()) {
        const Id current = pending.back();
        pending.pop_back();
        const std::optional<Node> payload = node(current);
        if (!payload) continue;
        if (std::holds_alternative<SVGNode>(*payload)) ++count;
        for (const Id child : children(current)) pending.push_back(child);
    }
    return count;
}

std::expected<Id, Refusal> Editor::resolve(const NodeRef& reference) const {
    std::optional<Id> found;
    if (std::holds_alternative<RootRef>(reference)) {
        const Id root =
            active_transaction_ ? active_transaction_->root() : document_.root();
        if (root != no_id) found = root;
    } else if (std::holds_alternative<HandleRef>(reference)) {
        const Id id = std::get<HandleRef>(reference).id;
        if (active_transaction_ ? active_transaction_->node(id)
                                : document_.node(id)) {
            found = id;
        }
    } else {
        const std::string& name = std::get<SvgIdRef>(reference).name;
        found = active_transaction_ ? active_transaction_->find(name)
                                    : document_.find(name);
        if (!found && name == "svg") found = root();
    }
    if (found) return *found;
    return std::unexpected(Refusal{fault::MissingShape{reference}});
}

std::expected<Id, Refusal> Editor::resolve_container(
    const NodeRef& reference) const {
    const std::expected<Id, Refusal> found = resolve(reference);
    if (!found) return std::unexpected(Refusal{fault::MissingContainer{reference}});
    const std::optional<Node> payload = node(*found);
    if (!payload || !is_container(*payload)) {
        return std::unexpected(Refusal{fault::NotContainer{reference}});
    }
    return *found;
}

std::optional<Node> Editor::node(Id id) const {
    return active_transaction_ ? active_transaction_->node(id)
                               : document_.node(id);
}

std::generator<Id> Editor::children(Id parent) const {
    if (active_transaction_) {
        for (const Id child : active_transaction_->children(parent)) {
            co_yield child;
        }
        co_return;
    }
    for (const Id child : document_.children(parent)) co_yield child;
}

std::optional<Id> Editor::parent(Id id) const {
    return active_transaction_ ? active_transaction_->parent(id)
                               : document_.parent(id);
}

std::optional<Id> Editor::find(std::string_view svg_id) const {
    return active_transaction_ ? active_transaction_->find(svg_id)
                               : document_.find(svg_id);
}
