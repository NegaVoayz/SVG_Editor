#include "pipeline_test_shared.hh"

namespace pipeline_test {

namespace {

void initialize_turned(Pipeline& pipeline) {
    CHECK(pipeline.planner.dispatch(Init{}).ok());
    CHECK(pipeline.planner.dispatch(CreateGroup{"turned"}).ok());
    CHECK(pipeline.planner
              .dispatch(CreateRect{"under-turned", units(0), units(0),
                                         units(10), units(10), std::nullopt,
                                         SvgIdRef{"turned"}})
              .ok());
    CHECK(pipeline.planner
              .dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"turned"}, rotated(90.0F)})
              .ok());
}

void initialize_turned_leaf(Pipeline& pipeline) {
    initialize_turned(pipeline);
    CHECK(pipeline.planner
              .dispatch(CreateRect{"turned-leaf", units(0), units(0),
                                         units(10), units(10), std::nullopt})
              .ok());
    CHECK(pipeline.planner
              .dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"turned-leaf"},
                                         rotated(90.0F)})
              .ok());
}

void run_turned_default_move(Pipeline& pipeline) {
    const Outcome moved = pipeline.planner.dispatch(
        Move{SvgIdRef{"turned"}, units(10), units(0)});
    CHECK(moved.ok());
    if (happened_with<event::Moved>(moved)) {
        const event::Moved& happening = std::get<event::Moved>(moved.event());
        CHECK(happening.mode == EditMode::Transform);
        CHECK(happening.nodes == 1);
    }
}

void check_turned_transform(const std::optional<Transform>& transform) {
    CHECK(transform.has_value());
    if (transform) {
        CHECK(transform_text(*transform) == "translate(10 0) rotate(90)");
    }
}

void check_under_turned(const std::optional<ElementShape>& child) {
    CHECK(child.has_value());
    if (!child) return;
    const std::optional<Shape::Rect> geometry = rect_of(*child);
    CHECK(geometry.has_value());
    if (!geometry) return;
    CHECK(to_text(geometry->x) == "0");
    CHECK(to_text(geometry->y) == "0");
}

void check_turned_default_tree(Pipeline& pipeline) {
    const Outcome after = show_tree(pipeline.planner, RootRef{});
    check_turned_transform(transform_in(after, "turned"));
    check_under_turned(node_in(after, "under-turned"));
}

void run_turned_params_move(Pipeline& pipeline) {
    const Outcome moved = pipeline.planner.dispatch(
        Move{SvgIdRef{"turned"}, units(10), units(0), EditTarget::Params,
             EditScope::Cascade});
    CHECK(moved.ok());
    if (happened_with<event::Moved>(moved)) {
        CHECK(std::get<event::Moved>(moved.event()).mode ==
              EditMode::Transform);
    }
}

void check_turned_params_result(Pipeline& pipeline) {
    const Outcome shown = pipeline.planner.dispatch(Show{SvgIdRef{"turned"}});
    if (std::holds_alternative<NodeView>(shown.view())) {
        CHECK(transform_text(std::get<NodeView>(shown.view()).transform) ==
              "translate(10 0) rotate(90)");
    }
}

void run_turned_leaf_move(Pipeline& pipeline) {
    const Outcome moved = pipeline.planner.dispatch(
        Move{SvgIdRef{"turned-leaf"}, units(10), units(0), EditTarget::Params,
             EditScope::Restrict});
    CHECK(moved.ok());
    if (happened_with<event::Moved>(moved)) {
        CHECK(std::get<event::Moved>(moved.event()).mode ==
              EditMode::Transform);
    }
}

void check_turned_leaf_move(Pipeline& pipeline) {
    const Outcome shown =
        pipeline.planner.dispatch(Show{SvgIdRef{"turned-leaf"}});
    if (!std::holds_alternative<NodeView>(shown.view())) return;
    const NodeView& view = std::get<NodeView>(shown.view());
    const std::optional<Shape::Rect> geometry = rect_of(view.shape);
    CHECK(geometry.has_value());
    if (geometry) {
        CHECK(to_text(geometry->x) == "0");
        CHECK(to_text(geometry->y) == "0");
    }
    CHECK(transform_text(view.transform) == "translate(10 0) rotate(90)");
}

void run_turned_leaf_scale(Pipeline& pipeline) {
    const Outcome scaled = pipeline.planner.dispatch(
        ScaleBy{SvgIdRef{"turned-leaf"}, 2.0F, EditTarget::Params,
                EditScope::Restrict});
    CHECK(scaled.ok());
    if (happened_with<event::Scaled>(scaled)) {
        CHECK(std::get<event::Scaled>(scaled.event()).mode ==
              EditMode::Transform);
    }
}

void check_turned_leaf_scale(Pipeline& pipeline) {
    const Outcome shown =
        pipeline.planner.dispatch(Show{SvgIdRef{"turned-leaf"}});
    if (std::holds_alternative<NodeView>(shown.view())) {
        CHECK(transform_text(std::get<NodeView>(shown.view()).transform) ==
              "rotate(90) scale(2 2)");
    }
}

}  // namespace

void test_turned_default_move() {
    Pipeline pipeline;
    initialize_turned(pipeline);
    run_turned_default_move(pipeline);
    check_turned_default_tree(pipeline);
}

void test_turned_params_move() {
    Pipeline pipeline;
    initialize_turned(pipeline);
    run_turned_params_move(pipeline);
    check_turned_params_result(pipeline);
}

void test_turned_leaf_move() {
    Pipeline pipeline;
    initialize_turned_leaf(pipeline);
    run_turned_leaf_move(pipeline);
    check_turned_leaf_move(pipeline);
}

void test_turned_leaf_scale() {
    Pipeline pipeline;
    initialize_turned_leaf(pipeline);
    run_turned_leaf_scale(pipeline);
    check_turned_leaf_scale(pipeline);
}

}  // namespace pipeline_test
