#include <stdexcept>
#include <utility>
#include <vector>

#include "TreeStoreSupport.hh"

namespace {

using tree_store_detail::Links;
using tree_store_detail::NodeRef;

void set_next(Node& node, Id next) {
    Links links = tree_store_detail::links_of(node);
    links.next = next;
    tree_store_detail::set_links(node, links);
}

void set_previous(Node& node, Id previous) {
    Links links = tree_store_detail::links_of(node);
    links.previous = previous;
    tree_store_detail::set_links(node, links);
}

}  // namespace

Id TreeStore::create_root(Edit& edit, Node payload) {
    if (root_ != no_id) {
        throw std::logic_error("TreeStore: the document already has a root");
    }
    root_ = edit.emplace(std::move(payload));
    return root_;
}

Id TreeStore::append_child(Edit& edit, Id parent, Node payload) {
    return insert_at(edit, parent, no_id, std::move(payload));
}

void TreeStore::attach_last(Edit& edit, Id parent, Id node) {
    attach_at(edit, parent, no_id, node);
}

Id TreeStore::insert_at(Edit& edit, Id parent, Id before, Node payload) {
    pending_changes_ = true;
    const NodeRef holder =
        tree_store_detail::require_staged(edit, parent);
    const std::optional<ChildAttr> attr = child_attr_of(holder.get());
    if (!attr) {
        throw std::logic_error("TreeStore: this node cannot hold children");
    }

    Id previous = attr->last_child;
    if (before != no_id) {
        const Links anchor = tree_store_detail::links_in(edit, before);
        if (anchor.parent != parent) {
            throw std::invalid_argument(
                "TreeStore: the node to place in front of is not a child of "
                "that parent");
        }
        previous = anchor.previous;
    }

    tree_store_detail::set_links(payload, Links{parent, previous, before});
    const Id child = edit.emplace(std::move(payload));
    link_neighbours(edit, parent, child, previous, before);
    return child;
}

void TreeStore::link_neighbours(Edit& edit, Id parent, Id child,
                                Id previous, Id before) {
    if (previous == no_id && before == no_id) {
        patch_child_attr(edit, parent, [child](ChildAttr& ends) {
            ends.first_child = child;
            ends.last_child = child;
        });
        return;
    }
    if (previous != no_id) {
        patch_node(edit, previous, [child](Node& node) {
            set_next(node, child);
        });
    } else {
        patch_child_attr(edit, parent,
                         [child](ChildAttr& ends) { ends.first_child = child; });
    }
    if (before != no_id) {
        patch_node(edit, before, [child](Node& node) {
            set_previous(node, child);
        });
    } else {
        patch_child_attr(edit, parent,
                         [child](ChildAttr& ends) { ends.last_child = child; });
    }
}

void TreeStore::attach_at(Edit& edit, Id parent, Id before, Id node) {
    pending_changes_ = true;
    validate_attach(edit, parent, before, node);
    detach(edit, node);

    // Read the target after detach: a same-level move changes an end or anchor.
    const std::optional<ChildAttr> ends =
        tree_store_detail::child_attr_in(edit, parent);
    Id previous = ends->last_child;
    if (before != no_id) {
        previous = tree_store_detail::links_in(edit, before).previous;
    }
    patch_node(edit, node, [parent, previous, before](Node& record) {
        tree_store_detail::set_links(record, Links{parent, previous, before});
    });
    link_neighbours(edit, parent, node, previous, before);
}

void TreeStore::validate_attach(Edit& edit, Id parent, Id before, Id node) {
    if (node == root_) {
        throw std::logic_error(
            "TreeStore: the root cannot be attached to anything");
    }
    if (parent == node) {
        throw std::logic_error("TreeStore: a node cannot hold itself");
    }
    if (before == node) {
        throw std::logic_error(
            "TreeStore: a node cannot be placed in front of itself");
    }
    const NodeRef holder =
        tree_store_detail::require_staged(edit, parent);
    if (!child_attr_of(holder.get())) {
        throw std::logic_error("TreeStore: this node cannot hold children");
    }
    static_cast<void>(tree_store_detail::require_staged(edit, node));
    for (Id walk = parent; walk != no_id;
         walk = tree_store_detail::links_in(edit, walk).parent) {
        if (walk == node) {
            throw std::logic_error(
                "TreeStore: a node cannot be moved inside itself");
        }
    }
    if (before != no_id) {
        const Links anchor = tree_store_detail::links_in(edit, before);
        if (anchor.parent != parent) {
            throw std::invalid_argument(
                "TreeStore: the node to place in front of is not a child of "
                "that parent");
        }
    }
}

void TreeStore::detach(Edit& edit, Id node) {
    const Links link = tree_store_detail::links_in(edit, node);
    if (link.parent == no_id) {
        throw std::logic_error(
            "TreeStore: this node is not linked under anything");
    }
    unlink_neighbours(edit, link.parent, link.previous, link.next);
}

void TreeStore::unlink_neighbours(Edit& edit, Id parent, Id previous,
                                  Id next) {
    if (previous == no_id && next == no_id) {
        patch_child_attr(edit, parent, [](ChildAttr& attr) {
            attr.first_child = no_id;
            attr.last_child = no_id;
        });
        return;
    }
    if (previous != no_id) {
        patch_node(edit, previous, [next](Node& record) {
            set_next(record, next);
        });
    } else {
        patch_child_attr(edit, parent,
                         [next](ChildAttr& attr) {
                             attr.first_child = next;
                         });
    }
    if (next != no_id) {
        patch_node(edit, next,
                   [previous](Node& record) {
                       set_previous(record, previous);
                   });
    } else {
        patch_child_attr(edit, parent,
                         [previous](ChildAttr& attr) {
                             attr.last_child = previous;
                         });
    }
}

void TreeStore::update(Edit& edit, Id node, Node payload) {
    pending_changes_ = true;
    const NodeRef stored = tree_store_detail::require_staged(edit, node);
    const std::optional<ChildAttr> stored_children =
        child_attr_of(stored.get());
    const std::optional<ChildAttr> new_children = child_attr_of(payload);
    if (stored_children.has_value() != new_children.has_value()) {
        throw std::logic_error(
            "TreeStore: an update cannot change whether a node holds children");
    }
    tree_store_detail::set_links(
        payload, tree_store_detail::links_of(stored.get()));
    if (stored_children) set_child_attr(payload, *stored_children);
    edit.replace(node, std::move(payload));
}

void TreeStore::erase_subtree(Edit& edit, Id node) {
    pending_changes_ = true;
    if (node == root_) {
        throw std::logic_error("TreeStore: the root cannot be erased");
    }
    static_cast<void>(tree_store_detail::require_staged(edit, node));
    detach(edit, node);

    std::vector<Id> pending{node};
    std::vector<Id> doomed;
    while (!pending.empty()) {
        const Id current = pending.back();
        pending.pop_back();
        const NodeRef found =
            tree_store_detail::require_staged(edit, current);
        doomed.push_back(current);
        append_children_to_pending(edit, found, pending);
    }
    for (const Id id : doomed) edit.erase(id);
}

void TreeStore::append_children_to_pending(Edit& edit, const NodeRef& record,
                                           std::vector<Id>& pending) {
    const std::optional<ChildAttr> children = child_attr_of(record.get());
    if (!children) return;
    for (Id child = children->first_child; child != no_id;) {
        const NodeRef child_node =
            tree_store_detail::require_staged(edit, child);
        pending.push_back(child);
        child = tree_store_detail::links_of(child_node.get()).next;
    }
}
