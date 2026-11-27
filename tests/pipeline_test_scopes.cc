#include "pipeline_test_shared.hh"

namespace pipeline_test {

void test_leaf_edit_scopes(Pipeline& pipeline) {
    const Outcome explicit_leaf_cascade =
        pipeline.planner.dispatch(Move{SvgIdRef{"box"}, units(1), units(1), EditTarget::Params, EditScope::Cascade});
    CHECK(explicit_leaf_cascade.ok());
    if (happened_with<event::Moved>(explicit_leaf_cascade)) {
        CHECK(std::get<event::Moved>(explicit_leaf_cascade.event()).mode == EditMode::Params);
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    const Outcome default_leaf_move = pipeline.planner.dispatch(Move{SvgIdRef{"box"}, units(1), units(1)});
    CHECK(default_leaf_move.ok());
    if (happened_with<event::Moved>(default_leaf_move)) {
        CHECK(std::get<event::Moved>(default_leaf_move.event()).mode == EditMode::Params);
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void check_restricted_mode(const Outcome& restricted_group) {
    CHECK(happened_with<event::Moved>(restricted_group));
    if (!happened_with<event::Moved>(restricted_group)) return;
    CHECK(std::get<event::Moved>(restricted_group.event()).mode ==
          EditMode::ContainerTransform);
}

void check_container_transform(const Outcome& layer) {
    CHECK(std::holds_alternative<NodeView>(layer.view()));
    if (!std::holds_alternative<NodeView>(layer.view())) return;
    CHECK(transform_text(std::get<NodeView>(layer.view()).transform) ==
          "translate(1 1)");
}

void check_unmoved_box(const Outcome& box) {
    CHECK(std::holds_alternative<NodeView>(box.view()));
    if (!std::holds_alternative<NodeView>(box.view())) return;
    const std::optional<Shape::Rect> geometry =
        rect_of(std::get<NodeView>(box.view()).shape);
    CHECK(geometry.has_value());
    if (geometry) CHECK(to_text(geometry->x) == "0");
}

void test_restricted_group(Pipeline& pipeline) {
    const Outcome restricted_group =
        pipeline.planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(1), EditTarget::Params, EditScope::Restrict});
    CHECK(restricted_group.ok());
    check_restricted_mode(restricted_group);
    check_container_transform(pipeline.planner.dispatch(Show{SvgIdRef{"layer"}}));
    check_unmoved_box(pipeline.planner.dispatch(Show{SvgIdRef{"box"}}));
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_group_transform_edit(Pipeline& pipeline) {
    const Outcome group_transform =
        pipeline.planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(1), EditTarget::Transform});
    CHECK(group_transform.ok());
    if (happened_with<event::Moved>(group_transform)) {
        CHECK(std::get<event::Moved>(group_transform.event()).mode == EditMode::Transform);
    }
    {
        const Outcome layer = pipeline.planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "translate(1 1)");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(refused_with<fault::TransformHasNoScope>(pipeline.planner.dispatch(
        Move{SvgIdRef{"box"}, units(1), units(1), EditTarget::Transform, EditScope::Cascade})));
}

void test_empty_group(Pipeline& pipeline) {
    // An empty container has no visible content to move, and changing its transform would
    // silently place whatever is inserted into it later. Both cascade and restrict refuse.
    CHECK(pipeline.planner.dispatch(CreateGroup{"empty-group"}).ok());
    CHECK(refused_with<fault::EmptyContainer>(
        pipeline.planner.dispatch(Move{SvgIdRef{"empty-group"}, units(1), units(0)})));
    CHECK(refused_with<fault::EmptyContainer>(pipeline.planner.dispatch(
        Move{SvgIdRef{"empty-group"}, units(1), units(0), EditTarget::Params, EditScope::Restrict})));
    CHECK(refused_with<fault::EmptyContainer>(
        pipeline.planner.dispatch(Move{SvgIdRef{"empty-group"}, units(1), units(0), EditTarget::Transform})));
    CHECK(refused_with<fault::EmptyContainer>(
        pipeline.planner.dispatch(ScaleBy{SvgIdRef{"empty-group"}, 2.0F})));
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_unit_conversion(Pipeline& pipeline) {
    // Units: mm and cm are one system and convert, in the unit the value was written
    // in; inches are the other system and are not mixed into it.
    const Outcome ruler = pipeline.planner.dispatch(CreateRect{"ruler", Length{2.0F, Length::Unit::Cm},
                                                             Length{0.0F, Length::Unit::Mm},
                                                             Length{10.0F, Length::Unit::Mm},
                                                             Length{10.0F, Length::Unit::Mm}, std::nullopt});
    CHECK(ruler.ok());
    CHECK(pipeline.planner.dispatch(Move{SvgIdRef{"ruler"}, Length{5.0F, Length::Unit::Mm}, Length{0.0F, Length::Unit::Mm},
                                EditTarget::Params, EditScope::Restrict})
              .ok());  // 2cm + 5mm = 2.5cm
    const Outcome inch_into_metric =
        pipeline.planner.dispatch(Move{SvgIdRef{"ruler"}, Length{1.0F, Length::Unit::In}, Length{0.0F, Length::Unit::Mm},
                              EditTarget::Params, EditScope::Restrict});
    CHECK(!inch_into_metric.ok());
    CHECK(refused_with<fault::IncompatibleLengths>(inch_into_metric));

    const Outcome converted = show_tree(pipeline.planner, RootRef{});
    const std::optional<ElementShape> ruler_row = node_in(converted, "ruler");
    CHECK(ruler_row.has_value());
    if (ruler_row) {
        const std::optional<Shape::Rect> geometry = rect_of(*ruler_row);
        CHECK(geometry.has_value());
        if (geometry) {
            const Length& x = std::get<Length>(geometry->x);
            CHECK(x.unit == Length::Unit::Cm);
            CHECK(std::fabs(x.value - 2.5F) < 0.001F);
        }
    }
}

void test_incompatible_units(Pipeline& pipeline) {
    // A user unit is not a px: its size is whatever the viewport says, so that pair is
    // refused even though one of the two is a plain number.
    CHECK(pipeline.planner.dispatch(Move{SvgIdRef{"box"}, units(5), units(0), EditTarget::Params, EditScope::Restrict}).ok());
    const Outcome px_into_user_unit =
        pipeline.planner.dispatch(Move{SvgIdRef{"box"}, Length{1.0F, Length::Unit::Px}, units(0), EditTarget::Params,
                              EditScope::Restrict});
    CHECK(!px_into_user_unit.ok());
    CHECK(refused_with<fault::IncompatibleLengths>(px_into_user_unit));

    const Outcome relative = pipeline.planner.dispatch(CreateRect{"relative", Percentage{50.0F}, Percentage{0.0F},
                                                                units(1), units(1), std::nullopt});
    CHECK(relative.ok());
    const Outcome into_percentage = pipeline.planner.dispatch(
        Move{SvgIdRef{"relative"}, units(1), units(0), EditTarget::Params, EditScope::Restrict});
    CHECK(!into_percentage.ok());
    CHECK(refused_with<fault::IncompatibleLengths>(into_percentage));
}

}  // namespace pipeline_test
