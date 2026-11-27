#pragma once

#include <cstddef>
#include <functional>
#include <generator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <mvcc_hive/mvcc_hive.hpp>

#include "History.hh"
#include "SVGNode.hh"
#include "StagedTree.hh"

// The child-list ends of a node, or nothing when its type cannot hold children.
std::optional<ChildAttr> child_attr_of(const Node& node);
bool set_child_attr(Node& node, const ChildAttr& attr);

struct TreeStoreStringHash {
    using is_transparent = void;
    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

struct TreeStoreStringEqual {
    using is_transparent = void;
    [[nodiscard]] bool operator()(std::string_view left,
                                  std::string_view right) const noexcept {
        return left == right;
    }
};

// The tree is one MVCC hive of Node records. A node carries its parent and its two
// sibling links, and a node that can hold children carries the two ends of its child
// list. The hive keeps old versions of a record, so a move or a payload edit writes a
// new version instead of moving a payload between slots.
//
// TreeStore is the only place in the project that opens an MVCCHive transaction or
// names its snapshot type. Document uses the viewing API for reads and hands the
// editing API to the Editor.
class TreeStore {
public:
    using Hive = mvcc_hive::MVCCHive<Node>;
    using Snapshot = Hive::Snapshot;
    using Edit = Hive::Transaction;
    static_assert(std::is_same_v<Id, Hive::VirtualId>, "a node handle has to be a hive virtual id");
    static_assert(std::is_same_v<CommitId, Hive::CommitId>, "a commit id has to be the hive's commit id");

    TreeStore();

    // Back to a fresh document: one root element, the canvas it is given (the default
    // for whichever side is missing), and no history at all.
    void reset(MaybeLengthPercentage width, MaybeLengthPercentage height);

    // Clear the arena without creating the throwaway root commit that reset() needs for
    // an interactive document. The loader uses this so its first bounded chunk can create
    // the real root and become the visible baseline in one commit.
    void reset_empty();

    // Validate and replace the whole tree with a staged value. The graph is checked
    // before the current tree is touched, then installed in bounded commits and made
    // the history baseline.
    void replace(StagedTree tree);

    // --- one user-level edit ---

    // The transaction is constructed by the caller, which is the one object that keeps
    // it alive for the whole edit. Direct initialization from the returned prvalue is
    // what lets a transaction hold the hive's non-movable transaction by value.
    Edit begin();
    // Open the first transaction after reset_empty(). Only the loader uses this: every
    // user-facing edit still has to begin from a live root.
    Edit begin_load();
    // Zero publishes with MVCCHive's automatic id; an empty commit is then no block.
    // A nonzero id is MVCCHive's explicit commit: it must exceed the hive's high-water
    // mark, and even an empty commit advances the checkout. A coordinator passes one
    // explicit id to every hive taking part in the edit.
    void commit(Edit& edit, CommitId commit = 0);
    void rollback(Edit& edit) noexcept;

    // --- history ---

    bool can_undo() const;
    bool can_redo() const;
    // What changed in the visible tree across the checkout being left or entered.
    TouchedNodes undo();
    TouchedNodes redo();

    // How many edits the history holds, and how many of them are applied.
    std::size_t depth() const;
    std::size_t position() const;

    // The commit the checkout stands on, which is what an edit's outcome is filed
    // under. Zero before a reset or a successful open has made a document.
    CommitId commit_id() const;

    // The commit at position zero, the floor established by a context command. It is
    // retained for checkout even though it is not one of the editable history entries.
    CommitId baseline_commit() const;

    // The commit at a zero-based history position. A coordinator uses the same value
    // for every hive that took part in that edit.
    std::optional<CommitId> commit_at(std::size_t position) const;

    // Move the checkout to a commit on the current branch. Nothing is committed and the
    // redo tail stays available. The result reports the checkout's position and the
    // visible nodes the jump changed; an unknown or pruned commit answers nothing.
    std::optional<HistoryCheckout> checkout(CommitId commit);

    // Forget the way back: the current tree stays and becomes the baseline.
    void clear_history();

    // --- viewing the tree at the current history position ---

    Id root() const { return root_; }

    // Whether a live document node lives at that id.
    bool has_node(Id node) const;

    // Whether the node version visible at the current checkout has an older retained
    // version. This asks the hive directly and does not copy or compare payloads.
    bool has_previous_version(Id node) const;

    // The node whose SVG id is this string. The name index is maintained alongside
    // commits and history checkouts, so resolution does not walk the tree.
    std::optional<Id> find(std::string_view svg_id) const;

    // The node itself, which throws std::out_of_range when no live node is there.
    const Node& record(Id node) const;

    // The node that holds this one, or no_id for the root and for an id that names
    // nothing.
    Id parent(Id node) const;

    std::generator<Id> children(Id parent) const;

    // --- edits, only inside a transaction ---

    // Create the first root of a store emptied by reset_empty().
    Id create_root(Edit& edit, Node payload);

    // A new node, placed last among the children of its parent.
    Id append_child(Edit& edit, Id parent, Node payload);

    // An existing node, unlinked from wherever it was and placed last among the
    // children of this parent.
    void attach_last(Edit& edit, Id parent, Id node);

    // The same two edits, placed before a sibling instead of at the end: the node lands
    // immediately before `before` among that parent's children, and no_id is the last
    // place again.
    Id insert_at(Edit& edit, Id parent, Id before, Node payload);
    void attach_at(Edit& edit, Id parent, Id before, Id node);

    // A node's payload, with its place in the tree and its child list untouched.
    // Whether the node can hold children is part of what the payload is, so an update
    // cannot change that; a kind change is a removal and a create.
    void update(Edit& edit, Id node, Node payload);

    // A node and everything under it, as one removal.
    void erase_subtree(Edit& edit, Id node);

private:
    using NodeRef = std::reference_wrapper<const Node>;
    using Pending = std::pair<std::size_t, Id>;
    enum class Direction { Undo, Redo };

    Id load_staged_node(Edit& edit, const Pending& item,
                        std::size_t tree_root, StagedNode& staged);
    static void enqueue_children(std::vector<Pending>& load,
                                 const StagedNode& staged, Id parent);

    // The node as the current checkout sees it.
    std::optional<NodeRef> live_node(Id node) const;

    // The virtual ids touched by `commit`, classified from the hive's public diff. The
    // diff entries include neighbours whose links a move changed, not just the node an
    // instruction named. Undo reports the inverse of insert/remove because the event
    // describes the effect of the operation being performed.
    TouchedNodes touched_by(Hive::CommitId commit, Direction direction) const;
    static TouchedNodes touched_by(const std::vector<Hive::Diff>& diffs,
                                   Direction direction);

    // Keep the current-checkout name index in step with the hive. Removals happen
    // before additions so a rename that exchanges names can be applied atomically.
    void synchronize_names(const std::vector<Hive::Diff>& diffs) noexcept;
    void synchronize_commit_names(CommitId commit) noexcept;
    void remove_name(Id node);
    void add_name(Id node);
    void rebuild_name_index() const;
    void remember_position(CommitId commit, std::size_t position) noexcept;
    std::optional<std::size_t> position_of(CommitId commit) const;

    template<typename Patch>
    void patch_node(Edit& edit, Id node, Patch&& patch) {
        const std::optional<NodeRef> found = edit.find(node);
        if (!found) throw std::out_of_range("TreeStore: no live node at this id");

        Node replacement = found->get();
        patch(replacement);
        edit.replace(node, std::move(replacement));
    }

    template<typename Patch>
    void patch_child_attr(Edit& edit, Id node, Patch&& patch) {
        patch_node(edit, node, [&patch](Node& record) {
            const std::optional<ChildAttr> current = child_attr_of(record);
            if (!current) throw std::logic_error("TreeStore: this node cannot hold children");
            ChildAttr replacement = *current;
            patch(replacement);
            set_child_attr(record, replacement);
        });
    }

    void link_neighbours(Edit& edit, Id parent, Id child, Id previous,
                         Id before);
    void validate_attach(Edit& edit, Id parent, Id before, Id node);
    void detach(Edit& edit, Id node);
    void unlink_neighbours(Edit& edit, Id parent, Id previous, Id next);
    void append_children_to_pending(Edit& edit, const NodeRef& record,
                                    std::vector<Id>& pending);

    // The checkout the hive reports and the id recorded beside it are the same state.
    // This is the invariant that keeps a history position and the hive commit from
    // drifting apart after a commit, undo, redo or checkpoint.
    void require_checkout_matches_view() const;

    // The hive, the current checkout snapshot, and the position/depth the front end
    // sees. MVCCHive owns the checkout itself; TreeStore does not keep redo snapshots
    // alive, so a new commit is free to discard the redo tail.
    Hive nodes_;
    std::optional<Snapshot> view_;
    Id root_ = no_id;
    // The commit at each position on the current branch; entry zero is the baseline.
    std::vector<CommitId> checkouts_;
    mutable std::unordered_map<std::string, Id, TreeStoreStringHash,
                               TreeStoreStringEqual>
        ids_by_name_;
    mutable std::unordered_map<Id, std::string> names_by_node_;
    std::unordered_map<CommitId, std::size_t> positions_by_commit_;
    std::size_t position_ = 0;
    bool pending_changes_ = false;
    mutable bool name_index_dirty_ = false;
};
