#include "TreeStore.hh"

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "TreeStoreSupport.hh"

namespace {

inline const LengthPercentage fresh_canvas_width =
    Length{800.0F, Length::Unit::UserUnit};
inline const LengthPercentage fresh_canvas_height =
    Length{600.0F, Length::Unit::UserUnit};
inline constexpr std::size_t nodes_per_commit = 1024;

Node make_root_payload(MaybeLengthPercentage width,
                       MaybeLengthPercentage height) {
    const std::optional<LengthPercentage> requested_width =
        present_length_percentage(width);
    const std::optional<LengthPercentage> requested_height =
        present_length_percentage(height);
    SVGNode element;
    element.identity_attr = IdentityAttr{"", ""};
    element.data = Container{
        ChildAttr{no_id, no_id},
        Container::SVG{
            maybe_length_percentage(requested_width ? *requested_width
                                                    : fresh_canvas_width),
            maybe_length_percentage(requested_height ? *requested_height
                                                     : fresh_canvas_height)}};
    return Node{std::move(element)};
}

void validate_staged_node(const StagedNode& node);

void require_valid_root(const StagedTree& tree) {
    if (tree.nodes.empty() || tree.root >= tree.nodes.size()) {
        throw std::invalid_argument(
            "TreeStore::replace: the staged tree has no valid root");
    }
}

void remember_name(std::unordered_set<std::string>& names,
                   const StagedNode& node) {
    const std::optional<std::string_view> name =
        tree_store_detail::svg_id_of(node.payload);
    if (!name) return;
    if (!names.emplace(*name).second) {
        throw std::invalid_argument(
            "TreeStore::replace: duplicate SVG id '" +
            std::string{*name} + "'");
    }
}

void enqueue_child(const StagedTree& tree, std::size_t child,
                   std::vector<bool>& reached,
                   std::size_t& reached_count,
                   std::vector<std::size_t>& pending) {
    if (child >= tree.nodes.size() || reached[child]) {
        throw std::invalid_argument(
            "TreeStore::replace: the staged tree is not a tree");
    }
    reached[child] = true;
    ++reached_count;
    pending.push_back(child);
}

void inspect_pending(const StagedTree& tree, std::vector<bool>& reached,
                     std::size_t& reached_count,
                     std::unordered_set<std::string>& names,
                     std::vector<std::size_t>& pending) {
    while (!pending.empty()) {
        const std::size_t index = pending.back();
        pending.pop_back();
        const StagedNode& node = tree.nodes[index];
        validate_staged_node(node);
        remember_name(names, node);
        for (const std::size_t child : node.children) {
            enqueue_child(tree, child, reached, reached_count, pending);
        }
    }
}

void validate_tree(const StagedTree& tree) {
    require_valid_root(tree);
    std::vector<bool> reached(tree.nodes.size(), false);
    std::vector<std::size_t> pending{tree.root};
    std::unordered_set<std::string> names;
    reached[tree.root] = true;
    std::size_t reached_count = 1;
    inspect_pending(tree, reached, reached_count, names, pending);
    if (reached_count != tree.nodes.size()) {
        throw std::invalid_argument(
            "TreeStore::replace: the staged tree is disconnected");
    }
}

void validate_staged_node(const StagedNode& node) {
    if (!node.children.empty() && !child_attr_of(node.payload)) {
        throw std::invalid_argument(
            "TreeStore::replace: a leaf has staged children");
    }
}

}  // namespace

TreeStore::TreeStore() = default;

void TreeStore::reset(MaybeLengthPercentage width,
                      MaybeLengthPercentage height) {
    checkouts_.reserve(1);
    positions_by_commit_.reserve(1);
    view_.reset();
    nodes_.clear();
    checkouts_.clear();
    ids_by_name_.clear();
    names_by_node_.clear();
    positions_by_commit_.clear();
    position_ = 0;
    name_index_dirty_ = false;

    auto edit = nodes_.begin_transaction();
    root_ = edit.emplace(
        make_root_payload(std::move(width), std::move(height)));
    static_cast<void>(edit.commit(next_commit_id()));
    nodes_.clear_history();
    view_ = nodes_.head();
    checkouts_.push_back(view_->commit_id());
    remember_position(view_->commit_id(), 0);
    require_checkout_matches_view();
}

void TreeStore::reset_empty() {
    view_.reset();
    nodes_.clear();
    checkouts_.clear();
    ids_by_name_.clear();
    names_by_node_.clear();
    positions_by_commit_.clear();
    position_ = 0;
    name_index_dirty_ = false;
    root_ = no_id;
}

void TreeStore::replace(StagedTree tree) {
    static_cast<void>(validate_tree(tree));
    ids_by_name_.reserve(tree.nodes.size());
    names_by_node_.reserve(tree.nodes.size());
    const std::size_t chunks =
        (tree.nodes.size() + nodes_per_commit - 1) / nodes_per_commit;
    checkouts_.reserve(chunks + 1);
    positions_by_commit_.reserve(chunks + 1);
    std::vector<Pending> load;
    load.reserve(tree.nodes.size());
    load.push_back(Pending{tree.root, no_id});
    reset_empty();
    std::size_t loaded = 0;
    while (loaded < tree.nodes.size()) {
        auto edit = begin_load();
        std::size_t batch = 0;
        while (!load.empty() && batch < nodes_per_commit) {
            const Pending item = load.back();
            load.pop_back();
            StagedNode& staged = tree.nodes[item.first];
            const Id handle = load_staged_node(edit, item, tree.root, staged);
            ++loaded;
            ++batch;
            enqueue_children(load, staged, handle);
        }
        commit(edit, next_commit_id());
    }
    clear_history();
}

Id TreeStore::load_staged_node(Edit& edit, const Pending& item,
                               std::size_t tree_root, StagedNode& staged) {
    if (item.first == tree_root) {
        return create_root(edit, std::move(staged.payload));
    }
    return append_child(edit, item.second, std::move(staged.payload));
}

void TreeStore::enqueue_children(std::vector<Pending>& load,
                                 const StagedNode& staged, Id parent) {
    for (std::size_t index = staged.children.size(); index > 0; --index) {
        load.push_back(Pending{staged.children[index - 1], parent});
    }
}
