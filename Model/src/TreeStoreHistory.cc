#include <array>
#include <cstddef>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

#include "TreeStoreSupport.hh"

namespace {

auto commit_edit(TreeStore::Edit& edit, CommitId commit, bool changed) {
    if (commit != 0) return edit.commit(commit);
    if (!changed) return edit.commit();
    return edit.commit(next_commit_id());
}

}  // namespace

TreeStore::Edit TreeStore::begin() {
    if (!view_) throw std::logic_error("TreeStore: no document");
    pending_changes_ = false;
    return nodes_.begin_transaction();
}

TreeStore::Edit TreeStore::begin_load() {
    pending_changes_ = false;
    return nodes_.begin_transaction();
}

void TreeStore::commit(Edit& edit, CommitId commit) {
    checkouts_.reserve(checkouts_.size() + 1);
    positions_by_commit_.reserve(positions_by_commit_.size() + 1);
    const Hive::CommitId before = view_ ? view_->commit_id() : 0;
    const Snapshot next = commit_edit(edit, commit, pending_changes_);
    pending_changes_ = false;
    view_ = next;
    if (next.commit_id() == before) return;

    synchronize_commit_names(next.commit_id());
    observe_commit_id(next.commit_id());
    if (checkouts_.empty()) {
        checkouts_.push_back(next.commit_id());
        remember_position(next.commit_id(), 0);
        position_ = 0;
        require_checkout_matches_view();
        return;
    }
    for (std::size_t index = position_ + 1; index < checkouts_.size(); ++index) {
        positions_by_commit_.erase(checkouts_[index]);
    }
    checkouts_.resize(position_ + 1);
    checkouts_.push_back(next.commit_id());
    position_ = checkouts_.size() - 1;
    remember_position(next.commit_id(), position_);
    require_checkout_matches_view();
}

void TreeStore::rollback(Edit& edit) noexcept {
    pending_changes_ = false;
    edit.rollback();
}

bool TreeStore::can_undo() const { return position_ > 0; }
bool TreeStore::can_redo() const { return position_ + 1 < checkouts_.size(); }

TouchedNodes TreeStore::touched_by(Hive::CommitId commit,
                                   Direction direction) const {
    const std::vector<Hive::Diff> diffs = nodes_.diffs(commit);
    return touched_by(diffs, direction);
}

TouchedNodes TreeStore::touched_by(const std::vector<Hive::Diff>& diffs,
                                   Direction direction) {
    static constexpr std::array<std::array<TouchedKind, 3>, 2> kinds{{
        {TouchedKind::Insert, TouchedKind::Update, TouchedKind::Remove},
        {TouchedKind::Remove, TouchedKind::Update, TouchedKind::Insert},
    }};
    TouchedNodes touched;
    touched.reserve(diffs.size());
    const auto& selected =
        kinds[direction == Direction::Undo ? 1U : 0U];
    for (const Hive::Diff& diff : diffs) {
        touched.push_back(TouchedNode{
            static_cast<Id>(diff.virtual_id),
            selected[static_cast<std::size_t>(diff.kind)]});
    }
    return touched;
}

TouchedNodes TreeStore::undo() {
    if (!can_undo()) return {};
    const Hive::CommitId commit = view_->commit_id();
    const std::vector<Hive::Diff> diffs = nodes_.diffs(commit);
    if (!nodes_.undo()) return {};
    --position_;
    view_ = nodes_.head();
    synchronize_names(diffs);
    require_checkout_matches_view();
    return touched_by(diffs, Direction::Undo);
}

TouchedNodes TreeStore::redo() {
    if (!can_redo()) return {};
    const std::vector<Hive::Diff> diffs =
        nodes_.diffs(checkouts_[position_ + 1]);
    if (!nodes_.redo()) return {};
    ++position_;
    view_ = nodes_.head();
    synchronize_names(diffs);
    require_checkout_matches_view();
    return touched_by(diffs, Direction::Redo);
}

std::size_t TreeStore::depth() const {
    return checkouts_.empty() ? 0 : checkouts_.size() - 1;
}

std::size_t TreeStore::position() const { return position_; }

CommitId TreeStore::commit_id() const {
    return view_ ? view_->commit_id() : 0;
}

CommitId TreeStore::baseline_commit() const {
    return checkouts_.empty() ? 0 : checkouts_.front();
}

std::optional<CommitId> TreeStore::commit_at(std::size_t position) const {
    if (checkouts_.size() < 2 || position >= checkouts_.size() - 1) {
        return std::nullopt;
    }
    return checkouts_[position + 1];
}

namespace {

void merge_touched(TouchedNodes& touched,
                   std::unordered_map<Id, std::size_t>& positions,
                   const TouchedNodes& steps) {
    for (const TouchedNode& step : steps) {
        const auto existing = positions.find(step.node);
        if (existing == positions.end()) {
            positions.emplace(step.node, touched.size());
            touched.push_back(step);
        } else {
            touched[existing->second].kind = step.kind;
        }
    }
}

}  // namespace

std::optional<HistoryCheckout> TreeStore::checkout(CommitId commit) {
    if (!view_) return std::nullopt;
    const std::optional<std::size_t> target = position_of(commit);
    if (!target) return std::nullopt;
    if (*target == position_) return HistoryCheckout{position_, {}, true};

    TouchedNodes touched;
    std::unordered_map<Id, std::size_t> positions;
    if (*target < position_) {
        while (position_ > *target) {
            const CommitId leaving = view_->commit_id();
            const std::vector<Hive::Diff> diffs =
                nodes_.diffs(leaving);
            if (!nodes_.undo()) {
                throw std::logic_error(
                    "TreeStore: checkout left the retained history");
            }
            --position_;
            view_ = nodes_.head();
            synchronize_names(diffs);
            merge_touched(touched, positions,
                          touched_by(diffs, Direction::Undo));
        }
    } else {
        while (position_ < *target) {
            const std::vector<Hive::Diff> diffs =
                nodes_.diffs(checkouts_[position_ + 1]);
            if (!nodes_.redo()) {
                throw std::logic_error(
                    "TreeStore: checkout left the retained history");
            }
            ++position_;
            view_ = nodes_.head();
            synchronize_names(diffs);
            merge_touched(touched, positions,
                          touched_by(diffs, Direction::Redo));
        }
    }
    require_checkout_matches_view();
    return HistoryCheckout{position_, std::move(touched), false};
}

void TreeStore::require_checkout_matches_view() const {
    if (!view_ || checkouts_.empty() || position_ >= checkouts_.size()) {
        return;
    }
    if (view_->commit_id() != checkouts_[position_]) {
        throw std::logic_error(
            "TreeStore: the hive checkout and the recorded commit disagree");
    }
}

void TreeStore::clear_history() {
    if (!view_) return;
    checkouts_.reserve(1);
    positions_by_commit_.reserve(1);
    const CommitId current =
        checkouts_.empty() ? view_->commit_id() : checkouts_[position_];
    view_.reset();
    nodes_.clear_history();
    checkouts_.clear();
    checkouts_.push_back(current);
    positions_by_commit_.clear();
    remember_position(current, 0);
    position_ = 0;
    view_ = nodes_.head();
    require_checkout_matches_view();
}
