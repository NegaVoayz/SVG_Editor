#include "Document.hh"

#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "TreeStore.hh"

namespace {

struct Links {
    Id parent;
    Id previous;
    Id next;
};

Links links_of(const Node& node) {
    return std::visit(
        [](const auto& payload) {
            return Links{payload.parent_id, payload.previous_sibling, payload.next_sibling};
        },
        node);
}

std::optional<std::string> svg_id_of(const Node& node) {
    if (!std::holds_alternative<SVGNode>(node)) return std::nullopt;
    const std::string& id = std::get<SVGNode>(node).identity_attr.id;
    if (id.empty()) return std::nullopt;
    return id;
}

}  // namespace

Id Document::root() const { return store_.root(); }

bool Document::has_document() const { return store_.root() != no_id; }

std::optional<Node> Document::node(Id id) const {
    if (!store_.has_node(id)) return std::nullopt;
    return store_.record(id);
}

bool Document::has_node(Id id) const { return store_.has_node(id); }

bool Document::has_previous_version(Id id) const {
    return store_.has_previous_version(id);
}

std::generator<Id> Document::children(Id parent) const { return store_.children(parent); }

std::optional<Id> Document::parent(Id node) const {
    const Id above = store_.parent(node);
    if (above == no_id) return std::nullopt;
    return above;
}

std::optional<Id> Document::find(std::string_view svg_id) const {
    return store_.find(svg_id);
}

std::size_t Document::element_count() const {
    if (!has_document()) return 0;

    std::size_t count = 0;
    std::vector<Id> pending;
    for (const Id child : store_.children(store_.root())) pending.push_back(child);
    while (!pending.empty()) {
        const Id current = pending.back();
        pending.pop_back();
        if (!store_.has_node(current)) continue;
        if (std::holds_alternative<SVGNode>(store_.record(current))) ++count;
        for (const Id child : store_.children(current)) pending.push_back(child);
    }
    return count;
}

Transform Document::transform(Id node) const {
    if (!store_.has_node(node)) return {};
    const Node& payload = store_.record(node);
    if (!std::holds_alternative<SVGNode>(payload)) return {};
    return std::get<SVGNode>(payload).transform_attr.transform;
}

Transaction Document::transaction() { return Transaction{*this}; }

bool Document::can_undo() const { return store_.can_undo(); }
bool Document::can_redo() const { return store_.can_redo(); }
bool Document::undo_barred_by_io() const { return io_barrier_; }
TouchedNodes Document::undo() { return store_.undo(); }
TouchedNodes Document::redo() { return store_.redo(); }
std::size_t Document::depth() const { return store_.depth(); }
std::size_t Document::position() const { return store_.position(); }
CommitId Document::commit_id() const { return store_.commit_id(); }
CommitId Document::baseline_commit() const { return store_.baseline_commit(); }
std::optional<CommitId> Document::commit_at(std::size_t position) const { return store_.commit_at(position); }

std::optional<HistoryCheckout> Document::checkout(CommitId commit) { return store_.checkout(commit); }

void Document::replace(StagedTree tree) {
    store_.replace(std::move(tree));
    io_barrier_ = true;
}

void Document::reset(MaybeLengthPercentage width, MaybeLengthPercentage height) {
    store_.reset(std::move(width), std::move(height));
    io_barrier_ = true;
}

void Document::clear_history(bool io) {
    store_.clear_history();
    io_barrier_ = io;
}

void Document::begin_instruction() {
    instruction_open_ = true;
    instruction_commits_ = 0;
}

void Document::finish_instruction() {
    instruction_open_ = false;
    instruction_commits_ = 0;
}

void Document::note_commit() {
    if (!instruction_open_) return;
    if (instruction_commits_ != 0) {
        throw std::logic_error("Document: one instruction cannot commit more than once");
    }
    ++instruction_commits_;
}

Transaction::Transaction(Document& document) : document_(document), edit_(document.store_.begin()) {}

Transaction::~Transaction() {
    if (closed_) return;
    // The hives must never be left with a transaction open, and a destructor may
    // not throw, so a rollback that fails anyway is swallowed here.
    try {
        rollback();
    } catch (...) {
    }
}

void Transaction::require_open() const {
    if (closed_) throw std::logic_error("Transaction: this edit is already closed");
}

Id Transaction::root() const { return document_.root(); }

std::optional<Node> Transaction::node(Id id) const {
    if (closed_ || erased_.contains(id)) return std::nullopt;
    if (const auto staged = edit_.find(id)) return staged->get();
    return document_.node(id);
}

std::generator<Id> Transaction::children(Id parent) const {
    const std::optional<Node> holder = node(parent);
    if (!holder) co_return;
    const std::optional<ChildAttr> attr = child_attr_of(*holder);
    if (!attr) co_return;

    for (Id child = attr->first_child; child != no_id;) {
        const std::optional<Node> payload = node(child);
        if (!payload) throw std::logic_error("Transaction: a child link names no live node");
        co_yield child;
        child = links_of(*payload).next;
    }
}

std::optional<Id> Transaction::parent(Id id) const {
    const std::optional<Node> payload = node(id);
    if (!payload) return std::nullopt;
    const Id above = links_of(*payload).parent;
    return above == no_id ? std::nullopt : std::optional<Id>{above};
}

std::optional<Id> Transaction::find(std::string_view svg_id) const {
    if (svg_id.empty()) return std::nullopt;
    const auto staged = staged_names_.find(svg_id);
    if (staged != staged_names_.end()) return staged->second;
    return document_.store_.find(svg_id);
}

Id Transaction::append_child(Id parent, Node payload) { return insert_at(parent, no_id, std::move(payload)); }

Id Transaction::append_subtree(Id parent, Subtree subtree) {
    const Id node = append_child(parent, std::move(subtree.payload));
    for (Subtree& child : subtree.children) append_subtree(node, std::move(child));
    return node;
}

void Transaction::attach_last(Id parent, Id node) { attach_at(parent, no_id, node); }

Id Transaction::insert_at(Id parent, Id before, Node payload) {
    require_open();
    const std::optional<std::string> name = svg_id_of(payload);
    if (name) {
        const std::optional<Id> existing = find(*name);
        if (existing) {
            throw std::invalid_argument("Transaction: duplicate SVG id '" +
                                        std::string{*name} + "'");
        }
    }
    const Id node = document_.store_.insert_at(edit_, parent, before, std::move(payload));
    if (name) staged_names_[std::string{*name}] = node;
    changed_ = true;
    return node;
}

void Transaction::attach_at(Id parent, Id before, Id node) {
    require_open();
    document_.store_.attach_at(edit_, parent, before, node);
    changed_ = true;
}

void Transaction::update(Id node, Node payload) {
    require_open();
    const std::optional<Node> previous = this->node(node);
    if (!previous) throw std::out_of_range("Transaction: no live node at this id");

    const std::optional<std::string> old_name = svg_id_of(*previous);
    const std::optional<std::string> new_name = svg_id_of(payload);
    if (new_name) {
        const std::optional<Id> existing = find(*new_name);
        if (existing && *existing != node) {
            throw std::invalid_argument("Transaction: duplicate SVG id '" +
                                        std::string{*new_name} + "'");
        }
    }
    document_.store_.update(edit_, node, std::move(payload));
    if (old_name) staged_names_[std::string{*old_name}] = std::nullopt;
    if (new_name) staged_names_[std::string{*new_name}] = node;
    changed_ = true;
}

void Transaction::erase(Id node) {
    require_open();
    std::vector<Id> pending{node};
    std::vector<Id> removed;
    while (!pending.empty()) {
        const Id current = pending.back();
        pending.pop_back();
        if (erased_.contains(current)) continue;
        for (const Id child : children(current)) pending.push_back(child);
        removed.push_back(current);
    }
    for (const Id current : removed) {
        const std::optional<Node> payload = this->node(current);
        if (!payload) continue;
        if (const std::optional<std::string> name = svg_id_of(*payload)) {
            staged_names_[std::string{*name}] = std::nullopt;
        }
    }
    erased_.insert(removed.begin(), removed.end());
    document_.store_.erase_subtree(edit_, node);
    changed_ = true;
}

void Transaction::commit(CommitId commit) {
    if (closed_) return;
    document_.note_commit();
    document_.store_.commit(edit_, commit);
    closed_ = true;
}

void Transaction::rollback() {
    if (closed_) return;
    closed_ = true;
    document_.store_.rollback(edit_);
}
