#include "document_test_shared.hh"

namespace document_test {

namespace {

struct TreeIds {
    Document document;
    Id root = no_id;
    Id holder = no_id;
    Id leaf = no_id;
    Id shape = no_id;
};

void setup_tree(TreeIds& value) {
    value.document.reset(Unset{}, Unset{});
    value.root = value.document.root();
    Transaction edit = value.document.transaction();
    value.holder = edit.append_child(value.root, group("holder"));
    value.leaf = edit.append_child(value.root, group("leaf"));
    value.shape = edit.append_child(value.root, rect("box"));
    edit.commit();
}

void check_update_and_attach(TreeIds& value) {
    {
        Transaction edit = value.document.transaction();
        edit.update(value.leaf, group("leaf-renamed"));
        edit.commit();
    }
    CHECK(!value.document.find("leaf").has_value());
    CHECK(value.document.find("leaf-renamed") == value.leaf);
    {
        Transaction edit = value.document.transaction();
        edit.attach_last(value.holder, value.leaf);
        edit.commit();
    }
    CHECK(child_ids(value.document, value.holder) ==
          std::vector<Id>({value.leaf}));
    value.document.undo();
    CHECK(child_ids(value.document, value.holder).empty());
    value.document.redo();
    CHECK(child_ids(value.document, value.holder) ==
          std::vector<Id>({value.leaf}));
}

void check_refused_moves(TreeIds& value) {
    {
        Transaction edit = value.document.transaction();
        CHECK(throws([&] { edit.attach_last(value.leaf, value.holder); }));
        CHECK(throws([&] { edit.attach_last(value.leaf, value.leaf); }));
        CHECK(throws([&] { edit.attach_last(value.leaf, value.root); }));
        CHECK(throws([&] { edit.attach_last(value.shape, value.leaf); }));
        CHECK(throws([&] {
            edit.append_child(value.shape, group("inside-a-rect"));
        }));
        CHECK(throws([&] { edit.erase(value.root); }));
    }
    CHECK(!value.document.find("inside-a-rect").has_value());
}

void check_insert_and_reorder(TreeIds& value) {
    Id frontmost = no_id;
    {
        Transaction edit = value.document.transaction();
        frontmost = edit.insert_at(
            value.root, child_ids(value.document, value.root)[0],
            group("frontmost"));
        edit.commit();
    }
    CHECK(child_ids(value.document, value.root)[0] == frontmost);
    value.document.undo();
    CHECK(!value.document.find("frontmost").has_value());
    value.document.redo();

    const std::vector<Id> order = child_ids(value.document, value.root);
    const Id last_child = order.back();
    {
        Transaction edit = value.document.transaction();
        edit.attach_at(value.root, order[0], last_child);
        edit.commit();
    }
    const std::vector<Id> reordered = child_ids(value.document, value.root);
    CHECK(reordered.front() == last_child);
    CHECK(reordered.size() == order.size());
    value.document.undo();
    CHECK(child_ids(value.document, value.root) == order);
    value.document.redo();
    CHECK(child_ids(value.document, value.root) == reordered);
}

}  // namespace

void check_tree_moves() {
    TreeIds value;
    setup_tree(value);
    check_update_and_attach(value);
    check_refused_moves(value);
    check_insert_and_reorder(value);
}

void check_staged_replacement() {
    Document staged;
    staged.replace(StagedTree{
        {StagedNode{svg_root(), {1}}, StagedNode{rect("staged"), {}}}, 0});
    CHECK(staged.has_document());
    CHECK(staged.find("staged").has_value());
    CHECK(staged.element_count() == 1);
    CHECK(staged.depth() == 0);
    CHECK(staged.undo_barred_by_io());
    const Id root = staged.root();
    const Id child = *staged.find("staged");
    CHECK(throws([&] {
        staged.replace(StagedTree{
            {StagedNode{svg_root(), {1}}, StagedNode{rect("leaf-parent"), {2}},
             StagedNode{rect("child"), {}}},
            0});
    }));
    CHECK(staged.root() == root);
    CHECK(staged.find("staged") == child);
    CHECK(!staged.find("leaf-parent").has_value());
}

void check_reset_and_clear() {
    Document document;
    document.reset(Length{1024.0F, Length::Unit::Px}, Unset{});
    CHECK(child_ids(document, document.root()).empty());
    CHECK(document.depth() == 0);
    CHECK(!document.can_undo());
    CHECK(!document.can_redo());
    const std::optional<Container::SVG> canvas = canvas_of(document);
    CHECK(canvas.has_value());
    if (canvas) {
        CHECK(to_text(*present_length_percentage(canvas->width)) == "1024px");
        CHECK(to_text(*present_length_percentage(canvas->height)) == "600");
    }

    Id kept = no_id;
    {
        Transaction edit = document.transaction();
        kept = edit.append_child(document.root(), group("after-reset"));
        edit.commit();
    }
    document.undo();
    CHECK(!document.find("after-reset").has_value());
    document.redo();
    CHECK(document.find("after-reset") == kept);
    {
        Transaction edit = document.transaction();
        edit.append_child(document.root(), group("newer"));
        edit.commit();
    }
    const CommitId before_clear = document.commit_id();
    document.clear_history();
    CHECK(document.commit_id() == before_clear);
    CHECK(!document.has_previous_version(document.root()));
    CHECK(document.depth() == 0);
    CHECK(document.position() == 0);
    CHECK(!document.undo_barred_by_io());
    CHECK(document.find("after-reset") == kept);
    CHECK(document.find("newer").has_value());
}

}  // namespace document_test
