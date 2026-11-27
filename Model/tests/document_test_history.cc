#include "document_test_shared.hh"

namespace document_test {

namespace {

struct HistoryState {
    Document document;
    Id a = no_id;
    Id b = no_id;
    CommitId baseline = 0;
    CommitId after_a = 0;
    CommitId after_b = 0;
};

Id append_group(Document& document, Id parent, std::string name,
                CommitId commit = 0) {
    Transaction edit = document.transaction();
    const Id node = edit.append_child(parent, group(std::move(name)));
    if (commit == 0) {
        edit.commit();
    } else {
        edit.commit(commit);
    }
    return node;
}

void setup_history(HistoryState& value) {
    value.document.reset(Unset{}, Unset{});
    value.baseline = value.document.commit_id();
    value.a = append_group(value.document, value.document.root(), "a",
                           next_commit_id());
    value.after_a = value.document.commit_id();
    value.b = append_group(value.document, value.document.root(), "b",
                           next_commit_id());
    value.after_b = value.document.commit_id();
}

void check_first_checkout(const std::optional<HistoryCheckout>& first, Id b) {
    CHECK(first.has_value());
    if (!first) return;
    CHECK(first->position == 1);
    CHECK(kind_of(first->touched, b) == TouchedKind::Remove);
}

void check_second_checkout(const std::optional<HistoryCheckout>& second, Id b) {
    CHECK(second.has_value());
    if (!second) return;
    CHECK(second->position == 2);
    CHECK(kind_of(second->touched, b) == TouchedKind::Insert);
}

bool is_no_effect(const std::optional<HistoryCheckout>& checkout) {
    if (!checkout) return false;
    return checkout->no_effect && checkout->touched.empty();
}

bool at_baseline(const std::optional<HistoryCheckout>& checkout) {
    return checkout && checkout->position == 0;
}

}  // namespace

void check_branching() {
    Document branch;
    branch.reset(Unset{}, Unset{});
    const Id root = branch.root();
    const CommitId baseline = branch.commit_id();
    CHECK(baseline != 0);
    const Id a = append_group(branch, root, "a");
    const CommitId after_a = branch.commit_id();
    CHECK(branch.undo().size() != 0);
    CHECK(branch.commit_id() == baseline);
    CHECK(branch.can_redo());
    {
        Transaction empty = branch.transaction();
        empty.commit();
    }
    CHECK(branch.can_redo());
    branch.redo();
    CHECK(branch.find("a") == a);
    branch.undo();
    const Id b = append_group(branch, root, "b");
    CHECK(b != a);
    CHECK(branch.commit_id() > after_a);
    CHECK(branch.find("b") == b);
    CHECK(!branch.find("a").has_value());
    CHECK(!branch.can_redo());
}

void check_checkout() {
    HistoryState value;
    setup_history(value);
    CHECK(value.baseline < value.after_a);
    CHECK(value.after_a < value.after_b);
    check_first_checkout(value.document.checkout(value.after_a), value.b);
    CHECK(value.document.commit_id() == value.after_a);
    CHECK(value.document.find("a") == value.a);
    CHECK(!value.document.find("b").has_value());
    CHECK(value.document.can_redo());

    check_second_checkout(value.document.checkout(value.after_b), value.b);
    CHECK(is_no_effect(value.document.checkout(value.after_b)));
    CHECK(at_baseline(value.document.checkout(value.baseline)));
    CHECK(!value.document.find("a").has_value());
    CHECK(!value.document.find("b").has_value());
    CHECK(!value.document.checkout(value.after_b + 1000).has_value());
}

void check_shared_commits() {
    Document left;
    Document right;
    left.reset(Unset{}, Unset{});
    right.reset(Unset{}, Unset{});
    const CommitId shared = next_commit_id();
    {
        Transaction edit = left.transaction();
        edit.append_child(left.root(), group("left"));
        edit.commit(shared);
    }
    {
        Transaction edit = right.transaction();
        edit.append_child(right.root(), group("right"));
        edit.commit(shared);
    }
    CHECK(left.commit_id() == shared);
    CHECK(right.commit_id() == shared);
    left.undo();
    right.undo();
    CHECK(left.commit_id() != shared);
    CHECK(right.commit_id() != shared);
    left.redo();
    right.redo();
    CHECK(left.commit_id() == shared);
    CHECK(right.commit_id() == shared);

    const CommitId aligned = next_commit_id();
    {
        Transaction edit = left.transaction();
        edit.commit(aligned);
    }
    {
        Transaction edit = right.transaction();
        edit.commit(aligned);
    }
    CHECK(left.commit_id() == aligned);
    CHECK(right.commit_id() == aligned);
}

}  // namespace document_test
