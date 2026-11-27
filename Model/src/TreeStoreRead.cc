#include <algorithm>
#include <generator>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "TreeStoreSupport.hh"

std::optional<Id> TreeStore::find(std::string_view svg_id) const {
    if (svg_id.empty()) return std::nullopt;
    if (name_index_dirty_) rebuild_name_index();
    const auto found = ids_by_name_.find(svg_id);
    if (found == ids_by_name_.end() || !live_node(found->second)) {
        return std::nullopt;
    }
    return found->second;
}

void TreeStore::remove_name(Id node) {
    const auto old = names_by_node_.find(node);
    if (old == names_by_node_.end()) return;
    const auto named = ids_by_name_.find(old->second);
    if (named != ids_by_name_.end() && named->second == node) {
        ids_by_name_.erase(named);
    }
    names_by_node_.erase(old);
}

void TreeStore::add_name(Id node) {
    const std::optional<tree_store_detail::NodeRef> payload = live_node(node);
    if (!payload) return;
    const std::optional<std::string_view> name =
        tree_store_detail::svg_id_of(payload->get());
    if (!name) return;

    const auto [position, inserted] =
        ids_by_name_.try_emplace(std::string{*name}, node);
    if (!inserted && position->second != node) {
        throw std::logic_error("TreeStore: duplicate SVG id '" +
                               std::string{*name} + "'");
    }
    names_by_node_[node] = std::string{*name};
}

void TreeStore::synchronize_names(
    const std::vector<Hive::Diff>& diffs) noexcept {
    name_index_dirty_ = true;
    try {
        std::unordered_set<Id> changed;
        changed.reserve(diffs.size());
        for (const Hive::Diff& diff : diffs) {
            changed.insert(static_cast<Id>(diff.virtual_id));
        }
        for (const Id node : changed) remove_name(node);
        for (const Id node : changed) add_name(node);
        name_index_dirty_ = false;
    } catch (...) {
        name_index_dirty_ = true;
    }
}

void TreeStore::synchronize_commit_names(CommitId commit) noexcept {
    try {
        synchronize_names(nodes_.diffs(commit));
    } catch (...) {
        name_index_dirty_ = true;
    }
}

void TreeStore::rebuild_name_index() const {
    name_index_dirty_ = true;
    ids_by_name_.clear();
    names_by_node_.clear();
    if (!view_) {
        name_index_dirty_ = false;
        return;
    }

    std::vector<Id> pending{root_};
    while (!pending.empty()) {
        const Id node = pending.back();
        pending.pop_back();
        const std::optional<NodeRef> payload = live_node(node);
        if (!payload) {
            throw std::logic_error(
                "TreeStore: a tree link names no live node");
        }
        const std::optional<std::string_view> name =
            tree_store_detail::svg_id_of(payload->get());
        if (name) {
            const auto [position, inserted] =
                ids_by_name_.try_emplace(std::string{*name}, node);
            if (!inserted && position->second != node) {
                throw std::logic_error(
                    "TreeStore: duplicate SVG id '" +
                    std::string{*name} + "'");
            }
            names_by_node_.emplace(node, std::string{*name});
        }
        for (const Id child : children(node)) pending.push_back(child);
    }
    name_index_dirty_ = false;
}

void TreeStore::remember_position(CommitId commit,
                                  std::size_t position) noexcept {
    try {
        positions_by_commit_[commit] = position;
    } catch (...) {
    }
}

std::optional<std::size_t> TreeStore::position_of(CommitId commit) const {
    const auto found = positions_by_commit_.find(commit);
    if (found != positions_by_commit_.end() &&
        found->second < checkouts_.size() &&
        checkouts_[found->second] == commit) {
        return found->second;
    }
    const auto linear = std::ranges::find(checkouts_, commit);
    if (linear == checkouts_.end()) return std::nullopt;
    return static_cast<std::size_t>(
        std::distance(checkouts_.begin(), linear));
}

bool TreeStore::has_node(Id node) const {
    return live_node(node).has_value();
}

bool TreeStore::has_previous_version(Id node) const {
    return view_ && view_->has_previous_version(node);
}

const Node& TreeStore::record(Id node) const {
    const std::optional<tree_store_detail::NodeRef> found = live_node(node);
    if (!found) throw std::out_of_range("TreeStore: no live node at this id");
    return found->get();
}

std::optional<TreeStore::NodeRef> TreeStore::live_node(Id node) const {
    if (!view_) return std::nullopt;
    const auto found = view_->find(node);
    if (!found) return std::nullopt;
    return *found;
}

Id TreeStore::parent(Id node) const {
    const std::optional<tree_store_detail::NodeRef> found = live_node(node);
    if (!found) return no_id;
    return tree_store_detail::links_of(found->get()).parent;
}

std::generator<Id> TreeStore::children(Id parent) const {
    const std::optional<tree_store_detail::NodeRef> held = live_node(parent);
    if (!held) co_return;

    const std::optional<ChildAttr> attr = child_attr_of(held->get());
    if (!attr) co_return;

    for (Id child = attr->first_child; child != no_id;) {
        const std::optional<tree_store_detail::NodeRef> node = live_node(child);
        if (!node) {
            throw std::logic_error(
                "TreeStore: a child link names no live node");
        }
        co_yield child;
        child = tree_store_detail::links_of(node->get()).next;
    }
}
