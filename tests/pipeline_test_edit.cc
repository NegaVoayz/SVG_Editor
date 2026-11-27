#include "pipeline_test_shared.hh"

namespace pipeline_test {

void test_refused_context(Pipeline& pipeline) {
    // a context change is the Model's file layer: a missing file and a file that is not
    // valid SVG are both refused as structured context failures
    const Outcome missing = pipeline.planner.dispatch(Read{"no-such-file.svg"});
    CHECK(!missing.ok());
    CHECK(missing.kind == Kind::Context);
    CHECK(refused_with<fault::CannotReadFile>(missing));

    const Outcome unparsed = pipeline.planner.dispatch(Read{std::string(SVG_EDITOR_SOURCE_DIR) + "/docs/Structure.md"});
    CHECK(!unparsed.ok());
    CHECK(unparsed.kind == Kind::Context);
    CHECK(refused_with<fault::InvalidSvg>(unparsed));

    // A reference that names nothing is refused by the layer that owns the write path,
    // and the pipeline.document is left exactly as it was.
    const Outcome bad_handle = pipeline.planner.dispatch(Move{HandleRef{9999}, units(1), units(1)});
    CHECK(!bad_handle.ok());
    CHECK(bad_handle.kind == Kind::Change);
    CHECK(refused_with<fault::MissingShape>(bad_handle));

    const Outcome bad_name = pipeline.planner.dispatch(Delete{SvgIdRef{"nothing"}});
    CHECK(!bad_name.ok());
    CHECK(refused_with<fault::MissingShape>(bad_name));
}

void test_refused_edits(Pipeline& pipeline) {
    // and so is what the model refuses to do with a node that does exist
    const Outcome not_a_container = pipeline.planner.dispatch(AddTo{SvgIdRef{"box"}, SvgIdRef{"layer"}});
    CHECK(!not_a_container.ok());
    CHECK(refused_with<fault::NotContainer>(not_a_container));
    CHECK(child_ids(pipeline.document, pipeline.document.root()).size() == 2);

    const Outcome missing_container = pipeline.planner.dispatch(CreateGroup{"in_missing", SvgIdRef{"node9"}});
    CHECK(!missing_container.ok());
    CHECK(refused_with<fault::MissingContainer>(missing_container));
    const Outcome shape_as_container = pipeline.planner.dispatch(CreateGroup{"in_shape", SvgIdRef{"box"}});
    CHECK(!shape_as_container.ok());
    CHECK(refused_with<fault::NotContainer>(shape_as_container));

    const Outcome cannot_ungroup_shape = pipeline.planner.dispatch(Ungroup{SvgIdRef{"box"}});
    CHECK(!cannot_ungroup_shape.ok());
    CHECK(refused_with<fault::CannotUngroupNonContainer>(cannot_ungroup_shape));
    const Outcome cannot_ungroup_missing = pipeline.planner.dispatch(Ungroup{SvgIdRef{"missing"}});
    CHECK(!cannot_ungroup_missing.ok());
    CHECK(refused_with<fault::MissingContainer>(cannot_ungroup_missing));
    const Outcome cannot_ungroup_top = pipeline.planner.dispatch(Ungroup{RootRef{}});
    CHECK(!cannot_ungroup_top.ok());
    CHECK(refused_with<fault::CannotUngroupTopLevelContainer>(cannot_ungroup_top));

    const Outcome zero_scale = pipeline.planner.dispatch(ScaleBy{SvgIdRef{"box"}, 0.0F});
    CHECK(!zero_scale.ok());
    CHECK(refused_with<fault::ScaleFactorNotPositive>(zero_scale));

    const Outcome rootless = pipeline.planner.dispatch(Delete{RootRef{}});
    CHECK(!rootless.ok());
    CHECK(refused_with<fault::RootCannotBeErased>(rootless));
    CHECK(pipeline.document.find("layer").has_value());
}

void test_duplicate_ids(Pipeline& pipeline) {
    // an id that is taken is refused, and one that is free is accepted
    const Outcome taken = pipeline.planner.dispatch(CreateGroup{"box"});
    CHECK(!taken.ok());
    CHECK(refused_with<fault::DuplicateId>(taken));
    CHECK(pipeline.planner.dispatch(CreateGroup{"other"}).ok());

    // The undo above left box at the root. Put it back under the group so the container
    // modes have a descendant to reach.
    CHECK(pipeline.planner.dispatch(AddTo{SvgIdRef{"layer"}, SvgIdRef{"box"}}).ok());
}

void check_cascade_event(const Outcome& first_cascade) {
    CHECK(happened_with<event::Moved>(first_cascade));
    if (!happened_with<event::Moved>(first_cascade)) return;
    const event::Moved& result = std::get<event::Moved>(first_cascade.event());
    CHECK(result.mode == EditMode::Cascade);
    CHECK(result.nodes == 1);
}

void check_identity_transform(const std::optional<Transform>& transform) {
    CHECK(transform.has_value());
    if (transform) CHECK(is_identity(*transform));
}

void check_rect_position(const std::optional<Shape::Rect>& geometry,
                         std::string_view x, std::string_view y) {
    CHECK(geometry.has_value());
    if (!geometry) return;
    CHECK(to_text(geometry->x) == x);
    CHECK(to_text(geometry->y) == y);
}

void check_box_at(const Outcome& tree, std::string_view id, std::string_view x,
                  std::string_view y) {
    const std::optional<ElementShape> row = node_in(tree, id);
    CHECK(row.has_value());
    if (!row) return;
    check_rect_position(rect_of(*row), x, y);
}

void test_cascade_move(Pipeline& pipeline) {
    // A container's default is cascade: its own transform is untouched and untransformed
    // descendants have their params changed.
    const Outcome first_cascade = pipeline.planner.dispatch(Move{SvgIdRef{"layer"}, units(3), units(4)});
    CHECK(first_cascade.ok());
    check_cascade_event(first_cascade);
    CHECK(pipeline.planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(1)}).ok());
    const Outcome after_moves = show_tree(pipeline.planner, RootRef{});
    CHECK(node_in(after_moves, "layer").has_value());
    check_identity_transform(transform_in(after_moves, "layer"));
    check_box_at(after_moves, "box", "4", "5");

    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    const Outcome after_both = show_tree(pipeline.planner, RootRef{});
    check_box_at(after_both, "box", "0", "0");
}

void test_leaf_transform(Pipeline& pipeline) {
    // A leaf can change either its transform or its own params, never a cascade.
    const Outcome leaf_transform =
        pipeline.planner.dispatch(Move{SvgIdRef{"box"}, units(2), units(3), EditTarget::Transform});
    CHECK(leaf_transform.ok());
    {
        const Outcome transformed = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(transformed.view())) {
            const NodeShape& payload = std::get<NodeView>(transformed.view()).shape;
            const std::optional<Shape::Rect> geometry = rect_of(payload);
            CHECK(geometry.has_value());
            if (geometry) {
                CHECK(to_text(geometry->x) == "0");
                CHECK(to_text(geometry->y) == "0");
            }
            const NodeView& node_view = std::get<NodeView>(transformed.view());
            CHECK(transform_text(node_view.transform) == "translate(2 3)");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_transform_chain(Pipeline& pipeline) {
    // The matrix keeps the millimetre translation, and the outer scale multiplies it.
    CHECK(pipeline.planner.dispatch(
              Move{SvgIdRef{"box"}, Length{1.0F, Length::Unit::Mm}, units(0), EditTarget::Transform})
              .ok());
    CHECK(pipeline.planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F, EditTarget::Transform}).ok());
    {
        const Outcome chained = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(chained.view())) {
            const Transform& transform = std::get<NodeView>(chained.view()).transform;
            CHECK(transform_text(transform) == "translate(2mm 0) scale(2 2)");
            CHECK(to_text(transform.e) == "2mm");
            CHECK(numeric_value(transform.f) == 0.0F);
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void check_box_shift(Pipeline& pipeline) {
    const Outcome child = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
    if (!std::holds_alternative<NodeView>(child.view())) return;
    const NodeView& view = std::get<NodeView>(child.view());
    const std::optional<Shape::Rect> geometry = rect_of(view.shape);
    CHECK(geometry.has_value());
    if (geometry) {
        CHECK(to_text(geometry->x) == "0");
        CHECK(to_text(geometry->y) == "0");
    }
    CHECK(transform_text(view.transform) == "translate(1 0) scale(2 2)");
}

void test_through_scale(Pipeline& pipeline) {
    // A cascade must not write a parent-space delta into the params of a node that has
    // its own transform. The operation becomes a step in front of that transform, so a
    // 2x child still moves by exactly 1 parent unit.
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"box"}, scaled(2.0F, 2.0F)}).ok());
    const Outcome through_scale = pipeline.planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(0)});
    CHECK(through_scale.ok());
    if (happened_with<event::Moved>(through_scale)) {
        CHECK(std::get<event::Moved>(through_scale.event()).nodes == 1);
    }
    check_box_shift(pipeline);
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_scale_through_scale(Pipeline& pipeline) {
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"box"}, scaled(2.0F, 2.0F)}).ok());
    const Outcome scale_through_scale = pipeline.planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 3.0F});
    CHECK(scale_through_scale.ok());
    {
        const Outcome child = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(child.view())) {
            const NodeView& view = std::get<NodeView>(child.view());
            const std::optional<Shape::Rect> geometry = rect_of(view.shape);
            CHECK(geometry.has_value());
            if (geometry) {
                CHECK(to_text(geometry->x) == "0");
                CHECK(to_text(geometry->w) == "10");
            }
            CHECK(transform_text(view.transform) == "scale(6 6)");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void check_nested_geometry(Pipeline& pipeline) {
    const Outcome deep = pipeline.planner.dispatch(Show{SvgIdRef{"deep"}});
    if (!std::holds_alternative<NodeView>(deep.view())) return;
    const std::optional<Shape::Rect> geometry =
        rect_of(std::get<NodeView>(deep.view()).shape);
    CHECK(geometry.has_value());
    if (geometry) {
        CHECK(to_text(geometry->x) == "0");
        CHECK(to_text(geometry->w) == "4");
    }
}

void check_nested_container(Pipeline& pipeline) {
    const Outcome inner = pipeline.planner.dispatch(Show{SvgIdRef{"inner"}});
    if (std::holds_alternative<NodeView>(inner.view())) {
        CHECK(transform_text(std::get<NodeView>(inner.view()).transform) ==
              "translate(1 0) scale(2 2)");
    }
}

void test_nested_transform(Pipeline& pipeline) {
    // A transformed nested container is the same boundary: the operation goes on the
    // container and the walk stops, rather than reaching its children twice.
    CHECK(pipeline.planner.dispatch(CreateGroup{"outer"}).ok());
    CHECK(pipeline.planner.dispatch(CreateGroup{"inner", SvgIdRef{"outer"}}).ok());
    CHECK(pipeline.planner.dispatch(CreateRect{"deep", units(0), units(0), units(4), units(4), std::nullopt,
                                            SvgIdRef{"inner"}})
              .ok());
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"inner"}, scaled(2.0F, 2.0F)}).ok());
    CHECK(pipeline.planner.dispatch(Move{SvgIdRef{"outer"}, units(1), units(0)}).ok());
    check_nested_geometry(pipeline);
    check_nested_container(pipeline);
    for (int edit = 0; edit < 5; ++edit) CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

}  // namespace pipeline_test
