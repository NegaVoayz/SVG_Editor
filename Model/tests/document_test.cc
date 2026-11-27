#include "document_test_shared.hh"

int main() {
    using namespace document_test;
    check_number_formatting();
    check_initial_document();
    check_name_overlay();
    check_commit_and_versions();
    check_undo_redo();
    check_transaction_cleanup();
    check_tree_moves();
    check_staged_replacement();
    check_reset_and_clear();
    check_branching();
    check_checkout();
    check_shared_commits();

    if (failures != 0) {
        std::printf("document: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("document: all checks passed\n");
    return 0;
}
