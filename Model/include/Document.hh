#pragma once

#include <cstddef>
#include <generator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "History.hh"
#include "StagedTree.hh"
#include "SVGNode.hh"
#include "TreeStore.hh"

class Editor;
class Transaction;

// The document is the tree and its history. It has two faces on purpose:
//
//   - the viewing API below never moves the history: root(), node(), children()
//     and find() read the tree the way it currently stands;
//   - the editing API is transaction(), a tree-level transaction, which is what
//     the Editor uses to turn one user intent into one undoable block.
//
// A handle (an Id) is the node's virtual id in the hive. Virtual ids are never
// reused, so a handle keeps naming the same stored record across edits and
// history moves; a record that is removed comes back with the same id when the
// snapshot that still shows it is selected. It is not a name to put in a file:
// the durable name of an element is its SVG id attribute, which is what find()
// looks up.
class Document {
public:
    // No document yet: there is no root until reset() makes a fresh one or replace()
    // installs a staged tree. This is the state the front end starts in, and the
    // reason every command but `init` and `read` can be refused before either has
    // happened.
    Document() = default;

    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;
    Document(Document&&) = delete;
    Document& operator=(Document&&) = delete;

    // --- viewing ---

    // The root <svg> node, or no_id while there is no document.
    Id root() const;

    // Whether a root exists. The root is the baseline, so erasing its children keeps
    // the document.
    bool has_document() const;

    // A copy of the payload stored at that handle, or nothing when no live node is
    // there. The hive exposes only immutable versions, but the document hands out
    // a copy so a caller's payload is not tied to the lifetime of a snapshot.
    std::optional<Node> node(Id id) const;

    // Whether a live document node lives at that handle, without copying its payload.
    // Resolving a `#<handle>` needs only the answer, not a relatively large payload copy.
    bool has_node(Id id) const;

    // Whether the node currently visible at the checkout has an older retained version.
    // This is the storage-level change predicate; it does not inspect descendants.
    bool has_previous_version(Id id) const;

    // The children of a node, in document order. Empty for a handle that holds
    // no node.
    std::generator<Id> children(Id parent) const;

    // The node a node sits inside, or nothing for the root, which sits inside
    // nothing. A command about order or about a level needs this: what `front` moves
    // a node to the front of, and what `ungroup` releases children into.
    std::optional<Id> parent(Id node) const;

    // The node whose SVG id attribute is this string. An empty id names nothing.
    std::optional<Id> find(std::string_view svg_id) const;

    // The matrix an element carries, or the identity when it has none. A node that does
    // not exist has the identity as well.
    Transform transform(Id node) const;

    // How many SVG elements the document holds below its root. Character data is not an
    // element, and the root <svg> is the document itself rather than one of its elements.
    std::size_t element_count() const;

    // --- editing ---

    // One tree-level transaction: see Transaction below.
    Transaction transaction();

    // --- history ---

    bool can_undo() const;
    bool can_redo() const;
    // Whether the history's baseline was established by an IO command (`init`, `read`
    // or `save`) rather than by an ordinary edit checkpoint.
    bool undo_barred_by_io() const;
    // Move one whole transaction back or forward, and return what that did to the
    // visible tree.
    TouchedNodes undo();
    TouchedNodes redo();

    // How many transactions the history holds, and how many of them are applied.
    std::size_t depth() const;
    std::size_t position() const;

    // The hive commit the checkout stands on. An explicit commit id makes this the
    // shared checkout id every participating hive reports.
    CommitId commit_id() const;

    // The retained state immediately after the last context change.
    CommitId baseline_commit() const;

    // The commit at a zero-based history position. A coordinator uses the same value
    // for every hive that took part in that edit.
    std::optional<CommitId> commit_at(std::size_t position) const;

    // Move to a commit in the current context's history, without committing anything.
    std::optional<HistoryCheckout> checkout(CommitId commit);

    // Replace the whole tree with a complete staged value. FileSystem parses a file
    // into this model-owned value, so no parser type has to enter Model.
    void replace(StagedTree tree);

    // --- the context ---

    // Back to a fresh document: an empty tree, the canvas it is given (default 800x600
    // for whichever side is missing), no history, and no file behind it.
    void reset(MaybeLengthPercentage width, MaybeLengthPercentage height);

    // Forget the history: the tree stays as it is and becomes the baseline, so
    // nothing before this point can be undone or redone. A saved document and a
    // resized canvas are checkpoints of that kind - they are what the file and the
    // frame behind the drawing now say, and undoing past them would leave the two
    // disagreeing about a state nobody wrote down.
    // `io` says why the baseline is being established: an IO command leaves undo at
    // that baseline refused with the IO-specific error. `init`, `read`, `save` and
    // `canvas` are IO commands; other checkpoints leave the generic "nothing to undo".
    void clear_history(bool io = false);

    friend class Transaction;
    friend class Editor;

private:
    // The arena is a member, not something behind another pointer: a document and
    // the tree it holds are built and destroyed as one object. The hive owns its
    // storage and cannot be moved, so neither can the document that holds it.
    TreeStore store_;
    bool io_barrier_ = false;

    // The Editor brackets one instruction with these. A translation may request one
    // commit, but a second one is a broken edit rather than two history entries with no
    // outcome for the first. Navigation instructions do not commit and leave the count
    // at zero.
    void begin_instruction();
    void finish_instruction();
    void note_commit();
    bool instruction_open_ = false;
    std::size_t instruction_commits_ = 0;
};

// One user-level edit. The ops are applied to the tree as they come, and the
// whole group is one block of the hive history, so undo() and redo() take the
// edit back and forward as a unit.
//
// A transaction that is destroyed without commit() rolls back, which is what
// makes an edit that fails half way harmless. Only one transaction can be open at
// a time. A read through Document while one is open sees the checkout, not the
// staged edit, and a second transaction must not be opened: the hive has one
// writer, so it would wait behind the first.
class Transaction {
public:
    explicit Transaction(Document& document);
    ~Transaction();

    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    // Whether any edit has been staged. The Editor's commit helper refuses an empty
    // translation; direct callers may still use an explicit empty commit to align a
    // second hive on the same checkout id.
    bool empty() const { return !changed_; }

    // --- transaction-scoped views ---

    // Reads see every edit staged so far, then fall back to the checkout the transaction
    // was opened from. A plugin batch uses the same view for each of its typed Intents, so
    // a later instruction can name a node an earlier instruction created.
    Id root() const;
    std::optional<Node> node(Id id) const;
    std::generator<Id> children(Id parent) const;
    std::optional<Id> parent(Id node) const;
    std::optional<Id> find(std::string_view svg_id) const;

    // Add a new node as the last child of a parent. The last place is the cheap
    // end for the link layout, and the new node's handle is returned.
    Id append_child(Id parent, Node payload);

    // Add a whole tree below a parent in one call, all within the transaction this
    // method belongs to. The root of the inserted tree is returned.
    Id append_subtree(Id parent, Subtree subtree);

    // Move an existing node under a parent, last among its siblings. The node
    // keeps its own children, and a node cannot be moved into its own subtree.
    void attach_last(Id parent, Id node);

    // The same two edits into a place of their own: the node lands immediately
    // before `before` among the parent's children, and no_id is the last place
    // again. A front end asks for one of these when a command is about order rather
    // than about being last - `front`, and the two halves of `group` and `ungroup`.
    Id insert_at(Id parent, Id before, Node payload);
    void attach_at(Id parent, Id before, Id node);

    // Replace a node's payload and leave its place in the tree alone.
    void update(Id node, Node payload);

    // Drop a node and everything under it. The active checkout treats the removed nodes
    // as absent; older snapshots still hold their payloads, so undo brings the same
    // handles back instead of allocating new ones.
    void erase(Id node);

    // Keep the edit as one block of the history. Zero uses MVCCHive's automatic id; a
    // coordinator editing several hives passes one explicit id to each commit().
    void commit(CommitId commit = 0);
    void rollback();  // drop it: nothing of it is left to redo

private:
    friend class Document;
    friend class Editor;
    void require_open() const;

    Document& document_;
    TreeStore::Edit edit_;
    std::unordered_set<Id> erased_;
    // std::nullopt records a name removed by this transaction; an Id records a name
    // introduced or moved here. The baseline TreeStore index stays untouched until
    // commit, so rollback cannot leak a staged name.
    std::unordered_map<std::string, std::optional<Id>, TreeStoreStringHash,
                       TreeStoreStringEqual>
        staged_names_;
    bool changed_ = false;
    bool closed_ = false;
};
