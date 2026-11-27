#pragma once

#include <functional>
#include <optional>
#include <string_view>

#include "TreeStore.hh"

namespace tree_store_detail {

using Edit = TreeStore::Hive::Transaction;
using NodeRef = std::reference_wrapper<const Node>;

struct Links {
    Id parent;
    Id previous;
    Id next;
};

[[nodiscard]] Links links_of(const Node& node);
[[nodiscard]] std::optional<std::string_view> svg_id_of(const Node& node);
void set_links(Node& node, Links links);
[[nodiscard]] std::optional<NodeRef> staged_node(Edit& edit, Id id);
[[nodiscard]] NodeRef require_staged(Edit& edit, Id id);
[[nodiscard]] Links links_in(Edit& edit, Id id);
[[nodiscard]] std::optional<ChildAttr> child_attr_in(Edit& edit, Id id);

}  // namespace tree_store_detail
