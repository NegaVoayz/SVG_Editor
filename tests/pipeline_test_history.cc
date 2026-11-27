#include "pipeline_test_shared.hh"

namespace pipeline_test {

namespace {

class HistoryReplay {
public:
    HistoryReplay() {
        CHECK(planner.dispatch(Init{}).ok());
        baseline = document.commit_id();
        CHECK(baseline != 0);
        CHECK(planner
                  .dispatch(Create{CreateRect{"r", units(0), units(0),
                                              units(1), units(1),
                                              std::nullopt}})
                  .ok());
        created = document.commit_id();
        CHECK(planner.dispatch(Move{SvgIdRef{"r"}, units(5), units(7)}).ok());
        moved = document.commit_id();
        CHECK(planner.dispatch(Set{SetClass{SvgIdRef{"r"}, "moved"}}).ok());
        classified = document.commit_id();
        CHECK(baseline < created);
        CHECK(created < moved);
        CHECK(moved < classified);
    }

    void undo_class() {
        const Outcome outcome = planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(outcome));
        if (!happened_with<event::Undone>(outcome)) return;
        const event::Undone& undone = std::get<event::Undone>(outcome.event());
        CHECK(undone.checkout == moved);
        CHECK(undone.original.has_value());
        if (!undone.original) return;
        CHECK(std::holds_alternative<event::AttributeSet>(*undone.original));
        if (std::holds_alternative<event::AttributeSet>(*undone.original)) {
            CHECK(std::get<event::AttributeSet>(*undone.original).attribute ==
                  "class");
            CHECK(std::get<event::AttributeSet>(*undone.original).value ==
                  "moved");
        }
    }

    void undo_move() {
        const Outcome outcome = planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(outcome));
        if (!happened_with<event::Undone>(outcome)) return;
        const event::Undone& undone = std::get<event::Undone>(outcome.event());
        CHECK(undone.checkout == created);
        CHECK(undone.original.has_value());
        if (!undone.original) return;
        CHECK(std::holds_alternative<event::Moved>(*undone.original));
        if (std::holds_alternative<event::Moved>(*undone.original)) {
            const event::Moved& moved_event =
                std::get<event::Moved>(*undone.original);
            CHECK(to_text(moved_event.dx) == "5");
            CHECK(to_text(moved_event.dy) == "7");
        }
    }

    void redo_move() {
        const Outcome outcome = planner.dispatch(Redo{});
        CHECK(happened_with<event::Redone>(outcome));
        if (!happened_with<event::Redone>(outcome)) return;
        const event::Redone& redone = std::get<event::Redone>(outcome.event());
        CHECK(redone.checkout == moved);
        CHECK(redone.original.has_value());
        if (redone.original) {
            CHECK(std::holds_alternative<event::Moved>(*redone.original));
        }
    }

    void redo_class() {
        const Outcome outcome = planner.dispatch(Redo{});
        CHECK(happened_with<event::Redone>(outcome));
        if (!happened_with<event::Redone>(outcome)) return;
        const event::Redone& redone = std::get<event::Redone>(outcome.event());
        CHECK(redone.checkout == classified);
        CHECK(redone.original.has_value());
        if (redone.original) {
            CHECK(std::holds_alternative<event::AttributeSet>(
                *redone.original));
        }
    }

    void record_history() {
        listed = planner.dispatch(ShowHistory{});
        CHECK(listed->ok());
        CHECK(std::holds_alternative<HistoryView>(listed->view()));
        if (!std::holds_alternative<HistoryView>(listed->view())) return;
        const HistoryView& history = std::get<HistoryView>(listed->view());
        const event::HistoryCursor& cursor = history.cursor.get();
        const event::HistoryEntries& entries = history.entries.get();
        CHECK(cursor.baseline == baseline);
        CHECK(cursor.head == classified);
        CHECK(cursor.position == 3);
        CHECK(cursor.depth == 3);
        CHECK(entries.size() == 3);
        if (entries.size() != 3) return;
        CHECK(entries[0].commit == created);
        CHECK(entries[0].position == 1);
        CHECK(entries[1].commit == moved);
        CHECK(entries[1].position == 2);
        CHECK(entries[2].commit == classified);
        CHECK(entries[2].position == 3);
        CHECK(std::holds_alternative<event::AttributeSet>(entries[2].outcome));
    }

    void record_recent_history() {
        const Outcome recent = planner.dispatch(ShowHistory{std::size_t{1}});
        CHECK(recent.ok());
        if (!std::holds_alternative<HistoryView>(recent.view())) return;
        const HistoryView& history = std::get<HistoryView>(recent.view());
        const event::HistoryEntries& entries = history.entries.get();
        CHECK(history.limit == 1);
        CHECK(entries.size() == 3);
        if (entries.size() != 3) return;
        CHECK(entries[0].commit == created);
        CHECK(entries[1].commit == moved);
        CHECK(entries[2].commit == classified);
    }

    void jump_to_moved() {
        jumped = planner.dispatch(Checkout{moved});
        CHECK(happened_with<event::CheckedOut>(*jumped));
        if (!happened_with<event::CheckedOut>(*jumped)) return;
        const event::CheckedOut& checkout =
            std::get<event::CheckedOut>(jumped->event());
        CHECK(checkout.commit == moved);
        CHECK(checkout.position == 2);
        CHECK(checkout.baseline == baseline);
        CHECK(checkout.timeline.entries.get().size() == 3);
        CHECK(!checkout.no_effect);
        CHECK(document.commit_id() == moved);
        CHECK(document.position() == 2);
        CHECK(document.can_redo());
    }

    void check_history_window() {
        const Outcome centered = planner.dispatch(ShowHistory{std::size_t{2}});
        CHECK(centered.ok());
        if (!std::holds_alternative<HistoryView>(centered.view())) return;
        const HistoryView& history = std::get<HistoryView>(centered.view());
        const event::HistoryCursor& cursor = history.cursor.get();
        const event::HistoryEntries& entries = history.entries.get();
        CHECK(cursor.baseline == baseline);
        CHECK(cursor.head == moved);
        CHECK(entries.size() == 3);
        if (entries.size() != 3) return;
        CHECK(entries[0].position == 1);
        CHECK(entries[1].position == 2);
        CHECK(entries[2].position == 3);
    }

    void check_anchored_window() {
        const Outcome anchored = planner.dispatch(ShowHistory{std::size_t{1}});
        CHECK(anchored.ok());
        if (!std::holds_alternative<HistoryView>(anchored.view())) return;
        const event::HistoryEntries& entries =
            std::get<HistoryView>(anchored.view()).entries.get();
        CHECK(entries.size() == 3);
        if (entries.size() != 3) return;
        CHECK(entries[0].position == 1);
        CHECK(entries[1].position == 2);
        CHECK(entries[2].position == 3);
    }

    void return_to_class() {
        CHECK(happened_with<event::CheckedOut>(
            planner.dispatch(Checkout{classified})));
        CHECK(document.commit_id() == classified);
        CHECK(document.position() == 3);
    }

    void check_same_head() {
        const Outcome same = planner.dispatch(Checkout{classified});
        CHECK(happened_with<event::CheckedOut>(same));
        if (!happened_with<event::CheckedOut>(same)) return;
        const event::CheckedOut& checkout =
            std::get<event::CheckedOut>(same.event());
        CHECK(checkout.position == 3);
        CHECK(checkout.no_effect);
        CHECK(checkout.touched.empty());
        CHECK(checkout.timeline.entries.get().size() == 3);
    }

    void check_baseline() {
        const Outcome baseline_view = planner.dispatch(Checkout{baseline});
        CHECK(happened_with<event::CheckedOut>(baseline_view));
        if (happened_with<event::CheckedOut>(baseline_view)) {
            const event::CheckedOut& checkout =
                std::get<event::CheckedOut>(baseline_view.event());
            CHECK(checkout.commit == baseline);
            CHECK(checkout.position == 0);
            CHECK(!checkout.no_effect);
            CHECK(checkout.timeline.entries.get().size() == 3);
        }
        CHECK(document.commit_id() == baseline);
        CHECK(document.position() == 0);
        CHECK(planner.dispatch(Checkout{classified}).ok());
    }

    void branch_after_undo() {
        CHECK(planner.dispatch(Undo{}).ok());
        CHECK(planner
                  .dispatch(Create{CreateCircle{"c", units(1), units(1),
                                                units(1), std::nullopt}})
                  .ok());
        branch = document.commit_id();
        CHECK(branch > classified);
        CHECK(document.commit_at(2) == branch);
    }

    void undo_branch() {
        const Outcome outcome = planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(outcome));
        if (!happened_with<event::Undone>(outcome)) return;
        const event::Undone& undone = std::get<event::Undone>(outcome.event());
        CHECK(undone.checkout == moved);
        CHECK(undone.original.has_value());
        if (undone.original) {
            CHECK(std::holds_alternative<event::Created>(*undone.original));
        }
    }

    void redo_branch() {
        const Outcome outcome = planner.dispatch(Redo{});
        CHECK(happened_with<event::Redone>(outcome));
        if (!happened_with<event::Redone>(outcome)) return;
        const event::Redone& redone = std::get<event::Redone>(outcome.event());
        CHECK(redone.checkout == branch);
        CHECK(redone.original.has_value());
        if (redone.original) {
            CHECK(std::holds_alternative<event::Created>(*redone.original));
        }
    }

    void undo_previous() {
        CHECK(planner.dispatch(Undo{}).ok());
        const Outcome outcome = planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(outcome));
        if (!happened_with<event::Undone>(outcome)) return;
        const event::Undone& undone = std::get<event::Undone>(outcome.event());
        CHECK(undone.checkout == created);
        CHECK(undone.original.has_value());
        if (undone.original) {
            CHECK(std::holds_alternative<event::Moved>(*undone.original));
        }
    }

    void check_live_views() const {
        if (std::holds_alternative<HistoryView>(listed->view())) {
            const HistoryView& history =
                std::get<HistoryView>(listed->view());
            CHECK(history.cursor.get().position == 1);
            CHECK(history.cursor.get().depth == 3);
            CHECK(history.entries.get().size() == 3);
            CHECK(history.entries.get()[2].commit == branch);
        }
        if (happened_with<event::CheckedOut>(*jumped)) {
            const HistoryView& timeline =
                std::get<event::CheckedOut>(jumped->event()).timeline;
            CHECK(timeline.cursor.get().position == 1);
            CHECK(timeline.cursor.get().depth == 3);
            CHECK(timeline.entries.get()[2].commit == branch);
        }
    }

private:
    Document document;
    Editor editor{document};
    FileSystem file_system{document};
    Planner planner{document, editor, file_system};
    CommitId baseline{0};
    CommitId created{0};
    CommitId moved{0};
    CommitId classified{0};
    CommitId branch{0};
    std::optional<Outcome> listed;
    std::optional<Outcome> jumped;
};

}  // namespace

void run_history_tests() {
    HistoryReplay replay;
    replay.undo_class();
    replay.undo_move();
    replay.redo_move();
    replay.redo_class();
    replay.record_history();
    replay.record_recent_history();
    replay.jump_to_moved();
    replay.check_history_window();
    replay.check_anchored_window();
    replay.return_to_class();
    replay.check_same_head();
    replay.check_baseline();
    replay.branch_after_undo();
    replay.undo_branch();
    replay.redo_branch();
    replay.undo_previous();
    replay.check_live_views();
}

}  // namespace pipeline_test
