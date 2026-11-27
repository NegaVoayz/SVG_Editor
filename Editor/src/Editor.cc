// The Editor itself: one intent in, one tree-level transaction out. What each
// instruction does is in the sources next to this one - Create.cc, Structure.cc,
// Payload.cc, History.cc - and this file is only the question of which of them answers.
#include "Editor.hh"

#include <cstdlib>
#include <exception>
#include <expected>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "Exhaustive.hh"
#include "NodeRef.hh"
#include "Outcome.hh"
#include "Translations.hh"

namespace {

template<typename T>
std::optional<event::EditEvent> edit_event_of(const T& value) {
    static_assert(std::is_constructible_v<event::EditEvent, T>,
                  "a non-edit event must be excluded explicitly");
    return event::EditEvent{value};
}

template<>
std::optional<event::EditEvent> edit_event_of<event::Undone>(const event::Undone&) {
    return std::nullopt;
}

template<>
std::optional<event::EditEvent> edit_event_of<event::Redone>(const event::Redone&) {
    return std::nullopt;
}

template<>
std::optional<event::EditEvent> edit_event_of<event::CheckedOut>(const event::CheckedOut&) {
    return std::nullopt;
}

std::optional<event::EditEvent> edit_event_of(const Event& event) {
    return std::visit(
        [](const auto& value) -> std::optional<event::EditEvent> {
            using T = std::decay_t<decltype(value)>;
            return edit_event_of<T>(value);
        },
        event);
}

}  // namespace

Editor::Editor(Document& document) : document_(document) {}

HistoryView Editor::history(std::optional<std::size_t> limit) {
    sync_history();
    return HistoryView{history_events_, history_cursor_, limit.value_or(default_history_limit)};
}

void Editor::refresh_history() {
    sync_history();
}

void Editor::sync_history() {
    // Entries above the checkout belong to the redo tail and have to stay for redo.
    // Only a baseline with no editable history at all makes every entry unreachable.
    if (document_.depth() == 0) history_events_.clear();
    history_cursor_ = event::HistoryCursor{document_.baseline_commit(), document_.commit_id(),
                                            document_.position(), document_.depth()};
}

std::optional<event::EditEvent> Editor::history_event(std::size_t position, CommitId commit) const {
    if (position >= history_events_.size()) return std::nullopt;
    const event::HistoryEntry& entry = history_events_[position];
    if (entry.commit != commit) return std::nullopt;
    return entry.outcome;
}

void Editor::prepare_history_storage(event::HistoryEntries& entries,
                                     std::size_t position) {
    entries.reserve(position + 1);
}

void Editor::record_history_event(event::HistoryEntries& entries,
                                  std::size_t position, CommitId commit,
                                  event::EditEvent outcome) {
    static_assert(
        std::is_nothrow_move_constructible_v<event::HistoryEntry>,
        "recording a prepared history event must not throw after commit");
    // A new edit after undo replaces the redo tail and the entries that described it.
    entries.resize(position);
    entries.push_back(
        event::HistoryEntry{commit, std::move(outcome), position + 1});
}

// The dispatch: the type of the instruction decides, and Translations.hh is where the
// specializations it may reach are declared. An instruction with no specialization and no
// element to build reaches the primary template, which fails the build naming the type.
Outcome Editor::translate(const ChangeIntent& intent) {
    sync_history();
    const std::size_t before_position = document_.position();
    const CommitId before_commit = document_.commit_id();
    Outcome outcome = refused(Kind::Change, fault::InternalError{});

    // History navigation is not a staged tree edit. It moves the Model checkout directly
    // and therefore must not happen while a transaction is open.
    if (std::holds_alternative<Undo>(intent) || std::holds_alternative<Redo>(intent) ||
        std::holds_alternative<Checkout>(intent)) {
        try {
            outcome = std::visit([this](const auto& value) { return handle(value); }, intent);
            sync_history();
            return outcome;
        } catch (const std::exception&) {
            return refused(Kind::Change, fault::InternalError{});
        }
    }

    Transaction edit = document_.transaction();
    active_transaction_ = &edit;
    document_.begin_instruction();
    bool committed = false;
    try {
        outcome = std::visit([this](const auto& value) { return handle(value); }, intent);
        std::optional<event::EditEvent> history_outcome;
        if (outcome.ok() && !edit.empty() &&
            std::holds_alternative<Event>(outcome.result)) {
            history_outcome = edit_event_of(outcome.event());
            if (history_outcome) {
                prepare_history_storage(before_position + 1);
            }
        }
        if (outcome.ok() && !edit.empty()) {
            commit_edit(edit);
            committed = true;
            if (history_outcome) {
                record_history_event(before_position, document_.commit_id(),
                                     std::move(*history_outcome));
            }
        }
    } catch (const std::exception& error) {
        if (const char* debug = std::getenv("SVG_EDITOR_DEBUG"); debug != nullptr && *debug != '\0') {
            std::cerr << "internal edit failure: " << error.what() << '\n';
        }
        outcome = refused(Kind::Change, fault::InternalError{});
    }
    active_transaction_ = nullptr;
    document_.finish_instruction();

    if (committed && clear_history_after_edit_) {
        document_.clear_history(true);
    }
    clear_history_after_edit_ = false;

    const std::size_t after_position = document_.position();
    const CommitId after_commit = document_.commit_id();
    if (committed && std::holds_alternative<Event>(outcome.result) &&
        after_commit > before_commit && after_position > 0 &&
        after_position != before_position + 1) {
        // One intent is one commit, so one new id is the only shape an outcome can
        // describe. History navigation reports an event too, but moves the checkout
        // without writing a new block, and is excluded by edit_event_of.
        if (const char* debug = std::getenv("SVG_EDITOR_DEBUG");
            debug != nullptr && *debug != '\0') {
            std::cerr << "internal edit failure: one instruction committed more "
                         "than once\n";
        }
        outcome = refused(Kind::Change, fault::InternalError{});
    }
    sync_history();
    return outcome;
}

void Editor::begin_transaction() {
    if (flow_transaction_) throw std::logic_error("Editor: a flow transaction is already open");
    sync_history();
    flow_before_position_ = document_.position();
    flow_before_commit_ = document_.commit_id();
    flow_transaction_.emplace(document_);
    active_transaction_ = &*flow_transaction_;
    document_.begin_instruction();
}

Outcome Editor::stage(const ChangeIntent& intent) {
    if (!flow_transaction_) {
        return refused(Kind::Change,
                       fault::PluginError{"", "an edit must run inside a transaction flow"});
    }
    if (std::holds_alternative<Undo>(intent) || std::holds_alternative<Redo>(intent) ||
        std::holds_alternative<Checkout>(intent)) {
        return refused(
            Kind::Change,
            fault::PluginError{"", "history navigation cannot run inside a tree transaction"});
    }
    if (!document_.has_document()) return no_document(Kind::Change);
    try {
        return std::visit([this](const auto& value) { return handle(value); }, intent);
    } catch (const std::exception& error) {
        if (const char* debug = std::getenv("SVG_EDITOR_DEBUG");
            debug != nullptr && *debug != '\0') {
            std::cerr << "internal flow edit failure: " << error.what() << '\n';
        }
        return refused(Kind::Change,
                       fault::PluginError{"", "the transaction step failed"});
    }
}

void Editor::commit_transaction(event::EditEvent event, std::size_t steps) {
    if (!flow_transaction_) throw std::logic_error("Editor: no flow transaction is open");
    if (flow_transaction_->empty()) {
        rollback_transaction();
        return;
    }

    if (std::holds_alternative<event::PluginTransaction>(event)) {
        std::get<event::PluginTransaction>(event).steps = steps;
    }
    prepare_history_storage(flow_before_position_ + 1);
    commit_edit(*flow_transaction_);
    const std::size_t after_position = document_.position();
    const CommitId after_commit = document_.commit_id();
    flow_transaction_.reset();
    active_transaction_ = nullptr;
    document_.finish_instruction();

    if (clear_history_after_edit_) document_.clear_history(true);
    clear_history_after_edit_ = false;

    if (after_position != flow_before_position_ + 1) {
        throw std::logic_error("Editor: a flow transaction did not create one history entry");
    }
    record_history_event(after_position - 1, after_commit, std::move(event));
    sync_history();
}

void Editor::rollback_transaction() {
    if (!flow_transaction_) return;
    active_transaction_ = nullptr;
    flow_transaction_.reset();
    document_.finish_instruction();
    clear_history_after_edit_ = false;
    sync_history();
}
