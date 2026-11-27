#include "pipeline_test_shared.hh"

namespace pipeline_test {

void test_create_shapes(Pipeline& pipeline) {
    // --- the rest of the editing vocabulary ---

    const std::optional<Id> layer = pipeline.document.find("layer");

    // A create says where the element goes, so a tree is built where it belongs
    // rather than moved there afterwards.
    const Outcome round = pipeline.planner.dispatch(CreateCircle{"c1", units(10), units(10), units(5),
                                                               Color{Color::RGB{0, 0, 255}}, SvgIdRef{"layer"}});
    CHECK(round.ok());
    const std::optional<Id> dot = pipeline.document.find("c1");
    CHECK(dot.has_value());
    if (dot && layer) CHECK(pipeline.document.parent(*dot) == layer);

    // a text element and the character data inside it are two nodes, and one
    // instruction is still one transaction
    CHECK(pipeline.planner.dispatch(CreateText{"title", units(20), units(40), "hello world"}).ok());
}

void test_created_text_content(Pipeline& pipeline) {
    const std::optional<Id> title = pipeline.document.find("title");
    CHECK(title.has_value());
    if (title) {
        const std::vector<Id> inside = child_ids(pipeline.document, *title);
        CHECK(inside.size() == 1);
        if (inside.size() == 1) {
            const std::optional<Node> content = pipeline.document.node(inside.front());
            CHECK(content.has_value());
            if (content) {
                CHECK(std::holds_alternative<PlainText>(*content));
                if (std::holds_alternative<PlainText>(*content)) {
                    CHECK(std::get<PlainText>(*content).content == "hello world");
                }
            }
        }
    }
}

void test_line_and_ellipse(Pipeline& pipeline) {
    // a line has no inside to fill, so the one colour it is given is a stroke
    CHECK(pipeline.planner.dispatch(CreateLine{"edge", units(0), units(0), units(10), units(10),
                                             Color{Color::RGB{255, 0, 0}}})
              .ok());
    if (const std::optional<Id> edge = pipeline.document.find("edge")) {
        const std::optional<Node> payload = pipeline.document.node(*edge);
        CHECK(payload.has_value());
        if (payload) {
            const SVGNode& line_element = std::get<SVGNode>(*payload);
            CHECK(line_element.paint_attr.stroke.has_value());
            CHECK(!line_element.paint_attr.fill.has_value());
        }
    }

    // an ellipse is its own kind, and its radii are its own values
    CHECK(pipeline.planner.dispatch(CreateEllipse{"oval", units(0), units(0), units(30), units(10), std::nullopt}).ok());
    CHECK(pipeline.document.find("oval").has_value());
}

void test_container_scale(Pipeline& pipeline) {
    // A container's default scale cascades into its descendants' params and leaves the
    // container's transform alone.
    const Outcome first_scale = pipeline.planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 2.0F});
    CHECK(first_scale.ok());
    if (happened_with<event::Scaled>(first_scale)) {
        const event::Scaled& result = std::get<event::Scaled>(first_scale.event());
        CHECK(result.mode == EditMode::Cascade);
        CHECK(result.nodes >= 1);
    }
    const Outcome after_scale = show_tree(pipeline.planner, RootRef{});
    const std::optional<ElementShape> grown_layer = node_in(after_scale, "layer");
    CHECK(grown_layer.has_value());
    const std::optional<Transform> grown_layer_transform = transform_in(after_scale, "layer");
    CHECK(grown_layer_transform && is_identity(*grown_layer_transform));
    const std::optional<ElementShape> grown_box = node_in(after_scale, "box");
    CHECK(grown_box.has_value());
    if (grown_box) {
        const std::optional<Shape::Rect> geometry = rect_of(*grown_box);
        CHECK(geometry.has_value());
        if (geometry) {
            CHECK(to_text(geometry->w) == "20");
            CHECK(to_text(geometry->h) == "20");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    {
        const Outcome back = show_tree(pipeline.planner, RootRef{});
        const std::optional<ElementShape> plain_layer = node_in(back, "layer");
        CHECK(plain_layer.has_value());
        const std::optional<Transform> plain_layer_transform = transform_in(back, "layer");
        CHECK(plain_layer_transform && is_identity(*plain_layer_transform));
    }
}

void test_leaf_scale(Pipeline& pipeline) {
    // A leaf's transform scale leaves its params where they are.
    const Outcome leaf_scale = pipeline.planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F, EditTarget::Transform});
    CHECK(leaf_scale.ok());
    {
        const Outcome grown = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(grown.view())) {
            const NodeShape& payload = std::get<NodeView>(grown.view()).shape;
            const std::optional<Shape::Rect> geometry = rect_of(payload);
            CHECK(geometry.has_value());
            if (geometry) CHECK(to_text(geometry->w) == "10");
            const NodeView& node_view = std::get<NodeView>(grown.view());
            CHECK(transform_text(node_view.transform) == "scale(2 2)");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_leaf_scale_scopes(Pipeline& pipeline) {
    const Outcome explicit_leaf_scale =
        pipeline.planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F, EditTarget::Params, EditScope::Cascade});
    CHECK(explicit_leaf_scale.ok());
    if (happened_with<event::Scaled>(explicit_leaf_scale)) {
        CHECK(std::get<event::Scaled>(explicit_leaf_scale.event()).mode == EditMode::Params);
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    const Outcome default_leaf_scale = pipeline.planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F});
    CHECK(default_leaf_scale.ok());
    if (happened_with<event::Scaled>(default_leaf_scale)) {
        CHECK(std::get<event::Scaled>(default_leaf_scale.event()).mode == EditMode::Params);
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_restricted_scale(Pipeline& pipeline) {
    const Outcome restricted_scale =
        pipeline.planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 2.0F, EditTarget::Params, EditScope::Restrict});
    CHECK(restricted_scale.ok());
    if (happened_with<event::Scaled>(restricted_scale)) {
        CHECK(std::get<event::Scaled>(restricted_scale.event()).mode == EditMode::ContainerTransform);
    }
    {
        const Outcome layer = pipeline.planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "scale(2 2)");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void test_group_transform_scale(Pipeline& pipeline) {
    const Outcome group_transform_scale =
        pipeline.planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 2.0F, EditTarget::Transform});
    CHECK(group_transform_scale.ok());
    if (happened_with<event::Scaled>(group_transform_scale)) {
        CHECK(std::get<event::Scaled>(group_transform_scale.event()).mode == EditMode::Transform);
    }
    {
        const Outcome layer = pipeline.planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "scale(2 2)");
        }
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

void check_grown_circle(const std::optional<ElementShape>& grown_dot) {
    CHECK(grown_dot.has_value());
    if (!grown_dot) return;
    const Shape& shape = std::get<Shape>(grown_dot->data);
    CHECK(std::holds_alternative<Shape::Circle>(shape.specific));
    if (!std::holds_alternative<Shape::Circle>(shape.specific)) return;
    const Shape::Circle& geometry = std::get<Shape::Circle>(shape.specific);
    CHECK(to_text(geometry.r) == "15");
    CHECK(to_text(geometry.cx) == "30");
}

void test_shape_scale(Pipeline& pipeline) {
    // A scale of a shape is its own values, and the whole instruction is one undo
    const std::optional<Id> dot = pipeline.document.find("c1");
    CHECK(dot.has_value());
    if (!dot) return;
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::StrokeWidth>{SvgIdRef{"c1"}, units(2)}).ok());
    CHECK(pipeline.planner.dispatch(ScaleBy{SvgIdRef{"c1"}, 3.0F, EditTarget::Params, EditScope::Restrict}).ok());
    const Outcome after_growth = show_tree(pipeline.planner, RootRef{});
    const std::optional<ElementShape> grown_dot = node_in(after_growth, "c1");
    check_grown_circle(grown_dot);
}

void test_shape_stroke_scale(Pipeline& pipeline) {
    const Outcome after_growth = show_tree(pipeline.planner, RootRef{});
    const std::optional<ElementShape> grown_dot = node_in(after_growth, "c1");
    CHECK(grown_dot.has_value());
    if (grown_dot) {
        const std::optional<LengthPercentage> stroke_width =
            present_length_percentage(grown_dot->paint_attr.stroke_width);
        CHECK(stroke_width.has_value());
        if (stroke_width) CHECK(to_text(*stroke_width) == "6");
    }
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
}

}  // namespace pipeline_test
