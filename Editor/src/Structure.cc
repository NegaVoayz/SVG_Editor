// The edits that change the shape of the tree rather than what a node holds: a node that
// goes away, and a node that ends up somewhere else - at one end of its level, under a
// new group, or standing where a group used to.
#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <variant>
#include <vector>

#include "Naming.hh"
#include "NodeRef.hh"
#include "Outcome.hh"
#include "Translations.hh"

namespace {

// Whether `candidate` is the ancestor itself or sits somewhere under it. Attaching an
// ancestor to a group built under one of its descendants would make the tree a cycle.
bool inside(const Transaction& transaction, Id candidate, Id ancestor) {
    for (Id walk = candidate; walk != no_id; walk = transaction.parent(walk).value_or(no_id)) {
        if (walk == ancestor) return true;
    }
    return false;
}

bool is_element(const std::optional<Node>& payload) {
    return payload && std::holds_alternative<SVGNode>(*payload);
}

std::optional<std::string> element_id(const std::optional<Node>& payload) {
    if (!is_element(payload)) return std::nullopt;
    const std::string& id = std::get<SVGNode>(*payload).identity_attr.id;
    return id.empty() ? std::nullopt : std::optional<std::string>{id};
}

// The name a top-level-container error should use: the root's SVG id when a parsed
// document gave it one, and the root reference otherwise.
std::string top_level_name(const Transaction& transaction) {
    const std::optional<std::string> id =
        element_id(transaction.node(transaction.root()));
    return id ? *id : std::string{"/"};
}

// The name a node's own error should use: its SVG id when it has one, and its handle
// otherwise. This is the node being ungrouped, not the root it hangs under.
std::string node_name(const Transaction& transaction, Id node) {
    const std::optional<std::string> id = element_id(transaction.node(node));
    return id ? *id : "#" + std::to_string(node);
}

bool counts_as_descendant(const std::optional<Node>& payload) {
    return payload.has_value() &&
           !std::holds_alternative<PlainText>(*payload);
}

void append_pending(const Transaction& transaction, Id node,
                    std::vector<Id>& pending) {
    for (const Id child : transaction.children(node)) pending.push_back(child);
}

// How many nodes a delete takes with the node itself. A leaf says nothing about
// descendants; a container reports the size of the subtree it removes. Character data
// belongs to the text element that holds it and is not a node a user can find, move or
// delete on its own, so a delete neither counts it nor reports it as removed.
std::size_t descendant_count(const Transaction& transaction, Id node) {
    std::size_t count = 0;
    std::vector<Id> pending =
        transaction.children(node) | std::ranges::to<std::vector<Id>>();
    while (!pending.empty()) {
        const Id current = pending.back();
        pending.pop_back();
        if (counts_as_descendant(transaction.node(current))) ++count;
        append_pending(transaction, current, pending);
    }
    return count;
}

}  // namespace

Outcome Editor::handle(const Delete& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());
    if (*node == edit.root()) return refused(Kind::Change, fault::RootCannotBeErased{});

    const std::size_t removed_below = descendant_count(edit, *node);
    const event::NodeName named = name_of(edit, *node);
    edit.erase(*node);
    return happened(Kind::Change, event::Deleted{named, removed_below});
}

Outcome Editor::handle(const AddTo& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> parent = resolve_container(intent.parent);
    if (!parent) return refused(Kind::Change, parent.error());
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());
    if (inside(edit, *parent, *node)) {
        return refused(Kind::Change, fault::CannotAddToOwnDescendant{intent.node});
    }

    // The child chain is SVG's paint order: the last child is painted on top.
    edit.attach_last(*parent, *node);
    return happened(Kind::Change, event::AddedTo{name_of(edit, *node), name_of(edit, *parent)});
}

// SVG paints children in document order, so the last child is the front. `front` and
// `back` name the two ends of the same child chain the tree prints.
Outcome Editor::handle(const Front& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());
    const std::optional<Id> parent = edit.parent(*node);
    if (!parent) {
        return refused(Kind::Change, fault::RootHasNoSiblings{});
    }

    const std::vector<Id> siblings =
        edit.children(*parent) | std::ranges::to<std::vector<Id>>();
    if (!siblings.empty() && siblings.back() == *node) {
        return happened(Kind::Change, event::AlreadyFront{name_of(edit, *node)});
    }

    edit.attach_last(*parent, *node);
    return happened(Kind::Change, event::MovedToFront{name_of(edit, *node), name_of(edit, *parent)});
}

Outcome Editor::handle(const Back& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());
    const std::optional<Id> parent = edit.parent(*node);
    if (!parent) {
        return refused(Kind::Change, fault::RootHasNoSiblings{});
    }

    const std::vector<Id> siblings =
        edit.children(*parent) | std::ranges::to<std::vector<Id>>();
    if (!siblings.empty() && siblings.front() == *node) {
        return happened(Kind::Change, event::AlreadyBack{name_of(edit, *node)});
    }

    edit.attach_at(*parent, siblings.front(), *node);
    return happened(Kind::Change, event::MovedToBack{name_of(edit, *node), name_of(edit, *parent)});
}

Outcome Editor::handle(const Group& intent) {
    Transaction& edit = transaction();
    if (intent.nodes.empty()) return refused(Kind::Change, fault::EmptyGroup{});
    if (!valid_svg_id(intent.id)) return refused(Kind::Change, fault::InvalidId{intent.id});
    if (reserved_svg_id(intent.id)) return refused(Kind::Change, fault::ReservedId{intent.id});
    if (edit.find(intent.id)) {
        return refused(Kind::Change, fault::DuplicateId{intent.id});
    }

    std::vector<Id> members;
    members.reserve(intent.nodes.size());
    for (const NodeRef& reference : intent.nodes) {
        const std::expected<Id, Refusal> member = resolve(reference);
        if (!member) return refused(Kind::Change, member.error());
        if (std::find(members.begin(), members.end(), *member) != members.end()) {
            return refused(Kind::Change, fault::DuplicateGroupMember{reference});
        }
        members.push_back(*member);
    }

    // The group takes the place of the first node it takes, which means standing before
    // the first sibling after that node which is not being taken itself.
    const Id first = members.front();
    const std::optional<Id> parent = edit.parent(first);
    if (!parent) {
        return refused(Kind::Change, fault::CannotGroupTopLevelContainer{top_level_name(edit)});
    }

    // The new group is made under `parent`, so taking one of parent's own ancestors would
    // put that container inside a group that is already inside it.
    for (std::size_t index = 0; index < members.size(); ++index) {
        if (inside(edit, *parent, members[index])) {
            return refused(Kind::Change, fault::CannotGroupIntoOwnDescendant{intent.nodes[index]});
        }
    }

    const auto taken = [&members](Id node) {
        return std::find(members.begin(), members.end(), node) != members.end();
    };
    Id anchor = no_id;  // nothing stands after them: the end of the list
    bool past_first = false;
    for (const Id sibling : edit.children(*parent)) {
        if (sibling == first) {
            past_first = true;
            continue;
        }
        if (past_first && !taken(sibling)) {
            anchor = sibling;
            break;
        }
    }

    const Id made = edit.insert_at(*parent, anchor, make_group(intent.id));
    // In the order they were written, so the group reads the way the command did.
    for (const Id member : members) edit.attach_last(made, member);
    return happened(Kind::Change,
                    event::Grouped{name_of(edit, made), name_of(edit, *parent), members.size()});
}

Outcome Editor::handle(const Ungroup& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> found = resolve(intent.node);
    if (!found) return refused(Kind::Change, fault::MissingContainer{intent.node});
    const Id node = *found;
    if (node == edit.root()) {
        return refused(Kind::Change, fault::CannotUngroupTopLevelContainer{top_level_name(edit)});
    }

    const std::optional<Node> payload = edit.node(node);
    if (!payload || !is_container(*payload)) {
        return refused(Kind::Change, fault::CannotUngroupNonContainer{intent.node});
    }

    const std::optional<Id> parent = edit.parent(node);
    if (!parent) {
        return refused(Kind::Change, fault::CannotUngroupTopLevelContainer{top_level_name(edit)});
    }
    // The root's direct children are the top level of the drawing. Releasing one into
    // the root would dissolve that level, so the container has to be changed in place
    // instead of ungrouped.
    if (*parent == edit.root()) {
        return refused(Kind::Change, fault::CannotUngroupTopLevelContainer{node_name(edit, node)});
    }

    const std::vector<Id> members =
        edit.children(node) | std::ranges::to<std::vector<Id>>();
    // What stood after the group keeps standing after its children: each of them is
    // placed before that node, in order, which leaves them in the order they had.
    const std::vector<Id> siblings =
        edit.children(*parent) | std::ranges::to<std::vector<Id>>();
    const auto at = std::find(siblings.begin(), siblings.end(), node);
    const Id anchor = (at != siblings.end() && at + 1 != siblings.end()) ? *(at + 1) : no_id;

    const event::NodeName erased = name_of(edit, node);
    const event::NodeName parent_name = name_of(edit, *parent);
    for (const Id member : members) edit.attach_at(*parent, anchor, member);
    edit.erase(node);
    return happened(Kind::Change, event::Ungrouped{erased, parent_name, members.size()});
}
