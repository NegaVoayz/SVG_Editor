#include "pipeline_test_shared.hh"

namespace pipeline_test {

void test_startup(Pipeline& pipeline) {
    // Before `init` or `read` there is no root, so every route that needs a pipeline.document
    // refuses with the same sentence.
    const Outcome before_init = show_tree(pipeline.planner, RootRef{});
    CHECK(!before_init.ok());
    CHECK(!pipeline.planner.dispatch(ShowChildren{RootRef{}}).ok());
    CHECK(before_init.kind == Kind::View);
    CHECK(refused_with<fault::NoDocument>(before_init));
    CHECK(refused_with<fault::NoDocument>(
        pipeline.planner.dispatch(HasChanged{SvgIdRef{"nothing"}})));
    const Outcome change_before_init = pipeline.planner.dispatch(CreateGroup{"early"});
    CHECK(!change_before_init.ok());
    CHECK(change_before_init.kind == Kind::Change);
    CHECK(refused_with<fault::NoDocument>(change_before_init));
    CHECK(refused_with<fault::NoDocument>(pipeline.planner.dispatch(Save{std::nullopt})));
    CHECK(!pipeline.document.has_document());

    // `read` is allowed without a pipeline.document; a read that fails leaves the absence alone.
    const Outcome read_before_init = pipeline.planner.dispatch(Read{"no-such-file.svg"});
    CHECK(!read_before_init.ok());
    CHECK(refused_with<fault::CannotReadFile>(read_before_init));
    CHECK(!pipeline.document.has_document());

    const Outcome bad_init = pipeline.planner.dispatch(Init{
        maybe_length_percentage(Length{-5.0F, Length::Unit::UserUnit}),
        maybe_length_percentage(Length{600.0F, Length::Unit::UserUnit})});
    CHECK(!bad_init.ok());
    CHECK(bad_init.kind == Kind::Context);
    CHECK(refused_with<fault::NonPositiveCanvas>(bad_init));
    CHECK(!pipeline.document.has_document());

    // `init` is the context instruction that makes the first root.
    CHECK(pipeline.planner.dispatch(Init{}).ok());
    const Outcome undo_at_init = pipeline.planner.dispatch(Undo{});
    CHECK(!undo_at_init.ok());
    CHECK(refused_with<fault::UndoAfterIo>(undo_at_init));

    const Outcome zero_canvas = pipeline.planner.dispatch(
        SetCanvas{maybe_length_percentage(Length{0.0F, Length::Unit::UserUnit}), Unset{}});
    CHECK(!zero_canvas.ok());
    CHECK(refused_with<fault::NonPositiveCanvas>(zero_canvas));
    const Outcome negative_rect =
        pipeline.planner.dispatch(CreateRect{"negative", units(0), units(0), Length{-1.0F, Length::Unit::UserUnit},
                                          units(1), std::nullopt});
    CHECK(!negative_rect.ok());
    CHECK(refused_with<fault::NegativeDimension>(negative_rect));
    CHECK(pipeline.document.find("negative") == std::nullopt);

}

void test_change_views(Pipeline& pipeline) {
    // a change goes through the Editor, and one instruction is one transaction
    const Outcome created = pipeline.planner.dispatch(CreateGroup{"layer"});
    CHECK(created.ok());
    CHECK(created.kind == Kind::Change);
    CHECK(happened_with<event::Created>(created));
    CHECK(child_ids(pipeline.document, pipeline.document.root()).size() == 1);
    CHECK(pipeline.document.find("layer").has_value());
    const std::size_t depth_before_change_check = pipeline.document.depth();
    const Outcome new_layer_change =
        pipeline.planner.dispatch(HasChanged{SvgIdRef{"layer"}});
    CHECK(new_layer_change.ok());
    CHECK(new_layer_change.kind == Kind::View);
    if (std::holds_alternative<ChangeView>(new_layer_change.view())) {
        const ChangeView& change = std::get<ChangeView>(new_layer_change.view());
        CHECK(!change.changed);
        CHECK(std::holds_alternative<SvgIdRef>(change.node));
    }
    CHECK(pipeline.document.depth() == depth_before_change_check);

    const Outcome shape = pipeline.planner.dispatch(
        CreateRect{"box", units(0), units(0), units(10), units(10), Color{Color::RGB{255, 0, 0}}});
    CHECK(shape.ok());
    CHECK(child_ids(pipeline.document, pipeline.document.root()).size() == 2);
    const Outcome root_children = pipeline.planner.dispatch(ShowChildren{RootRef{}});
    CHECK(root_children.ok());
    CHECK(std::holds_alternative<ChildrenView>(root_children.view()));
    if (std::holds_alternative<ChildrenView>(root_children.view())) {
        const ChildrenView& view = std::get<ChildrenView>(root_children.view());
        CHECK(view.children.size() == 2);
        CHECK(view.children[0].node == pipeline.document.find("layer"));
        CHECK(view.children[1].node == pipeline.document.find("box"));
    }
}

void test_reattach_and_show(Pipeline& pipeline) {
    // addto re-parents the shape, and move only changes its geometry
    const Outcome attached = pipeline.planner.dispatch(AddTo{SvgIdRef{"layer"}, SvgIdRef{"box"}});
    CHECK(attached.ok());
    const Outcome moved =
        pipeline.planner.dispatch(Move{SvgIdRef{"box"}, units(5), units(5), EditTarget::Params, EditScope::Restrict});
    CHECK(moved.ok());
    const std::size_t depth_before_changed_box = pipeline.document.depth();
    const Outcome changed_box = pipeline.planner.dispatch(HasChanged{SvgIdRef{"box"}});
    CHECK(changed_box.ok());
    if (std::holds_alternative<ChangeView>(changed_box.view())) {
        CHECK(std::get<ChangeView>(changed_box.view()).changed);
    }
    CHECK(pipeline.document.depth() == depth_before_changed_box);
}

void test_show_layer(Pipeline& pipeline) {
    const Outcome found = pipeline.planner.dispatch(Show{SvgIdRef{"layer"}});
    CHECK(found.ok());
    CHECK(found.kind == Kind::View);
    CHECK(std::holds_alternative<NodeView>(found.view()));
    if (std::holds_alternative<NodeView>(found.view())) {
        const NodeView& view = std::get<NodeView>(found.view());
        CHECK(view.node == pipeline.document.find("layer"));
        CHECK(view.parent.has_value());
        if (view.parent) CHECK(view.parent->node == pipeline.document.root());
    }
}

void test_show_box(Pipeline& pipeline) {
    const Outcome shown_box = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
    CHECK(std::holds_alternative<NodeView>(shown_box.view()));
    if (std::holds_alternative<NodeView>(shown_box.view())) {
        const NodeView& view = std::get<NodeView>(shown_box.view());
        CHECK(view.parent.has_value());
        if (view.parent) CHECK(view.parent->node == pipeline.document.find("layer"));
    }
    CHECK(!pipeline.planner.dispatch(Show{SvgIdRef{"nothing"}}).ok());
}

void test_root_tree(Pipeline& pipeline) {
    // the tree view is the tree: a row per node, with its depth and its payload
    const Outcome tree = show_tree(pipeline.planner, RootRef{});
    CHECK(tree.ok());
    CHECK(std::holds_alternative<TreeView>(tree.view()));
    if (std::holds_alternative<TreeView>(tree.view())) {
        const std::vector<TreeRow>& rows = std::get<TreeView>(tree.view()).rows;
        CHECK(rows.size() == 3);
        CHECK(rows[0].node == pipeline.document.root());
        CHECK(rows[1].node == pipeline.document.find("layer"));
        CHECK(rows[1].depth == 1);
        CHECK(rows[2].node == pipeline.document.find("box"));
        CHECK(rows[2].depth == 2);
        // the drawing needs to know which rows are the last child of their parent
        CHECK(rows[1].last);
        CHECK(rows[2].last);
    }
}

void check_subtree_layer(const Outcome& inside_layer, const Document& document) {
    CHECK(std::holds_alternative<TreeView>(inside_layer.view()));
    if (!std::holds_alternative<TreeView>(inside_layer.view())) return;
    const std::vector<TreeRow>& rows =
        std::get<TreeView>(inside_layer.view()).rows;
    CHECK(rows.size() == 2);
    CHECK(rows[0].node == document.find("layer"));
    CHECK(rows[0].depth == 0);
}

void check_box_geometry(const std::optional<Shape::Rect>& geometry) {
    CHECK(geometry.has_value());
    if (!geometry) return;
    CHECK(to_text(geometry->x) == "5");
    CHECK(to_text(geometry->w) == "10");
}

void check_box_fill(const std::optional<Color>& fill) {
    CHECK(fill.has_value());
    if (!fill) return;
    CHECK(std::holds_alternative<Color::RGB>(fill->specific));
}

void check_box_row(const std::optional<ElementShape>& box_row) {
    CHECK(box_row.has_value());
    if (!box_row) return;
    check_box_geometry(rect_of(*box_row));
    check_box_fill(fill_of(*box_row));
}

void test_subtree_tree(Pipeline& pipeline) {
    // and a subtree view is rooted where it was asked to be
    const Outcome inside_layer = show_tree(pipeline.planner, SvgIdRef{"layer"});
    CHECK(inside_layer.ok());
    check_subtree_layer(inside_layer, pipeline.document);
    CHECK(!show_tree(pipeline.planner, SvgIdRef{"nothing"}).ok());

    const Outcome tree = show_tree(pipeline.planner, RootRef{});
    check_box_row(node_in(tree, "box"));
}

void check_created_original(const std::optional<event::EditEvent>& original) {
    CHECK(original.has_value());
    if (original) CHECK(std::holds_alternative<event::Created>(*original));
}

void check_undone_create(const Outcome& undo_create,
                         const std::optional<Id>& box_before_undo) {
    CHECK(happened_with<event::Undone>(undo_create));
    if (!box_before_undo || !happened_with<event::Undone>(undo_create)) return;
    const event::Undone& undone = std::get<event::Undone>(undo_create.event());
    CHECK(kind_of(undone.touched, *box_before_undo) == TouchedKind::Remove);
    check_created_original(undone.original);
}

void check_redone_create(const Outcome& redo_create) {
    CHECK(happened_with<event::Redone>(redo_create));
    if (!happened_with<event::Redone>(redo_create)) return;
    const event::Redone& redone = std::get<event::Redone>(redo_create.event());
    check_created_original(redone.original);
}

void test_undo_redo_created(Pipeline& pipeline) {
    // One undo step is one instruction, in order: the move first, then the addto that
    // put the shape under the group, then the create that made it.
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(child_ids(pipeline.document, pipeline.document.root()).size() == 2);
    const std::optional<Id> box_before_undo = pipeline.document.find("box");
    const Outcome undo_create = pipeline.planner.dispatch(Undo{});
    CHECK(undo_create.ok());
    check_undone_create(undo_create, box_before_undo);
    CHECK(pipeline.document.find("box") == std::nullopt);
    CHECK(child_ids(pipeline.document, pipeline.document.root()).size() == 1);

    const Outcome redo_create = pipeline.planner.dispatch(Redo{});
    CHECK(redo_create.ok());
    check_redone_create(redo_create);
    CHECK(pipeline.document.find("layer").has_value());
    CHECK(pipeline.document.find("box").has_value());
    CHECK(child_ids(pipeline.document, pipeline.document.root()).size() == 2);
}

}  // namespace pipeline_test
