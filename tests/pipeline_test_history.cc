#include "pipeline_history_replay.hh"

namespace pipeline_test {

void run_history_tests() {
    detail::HistoryReplay replay;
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
