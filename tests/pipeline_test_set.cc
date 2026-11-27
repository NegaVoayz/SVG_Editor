#include "pipeline_test_shared.hh"

#include <algorithm>
#include <stdexcept>

namespace pipeline_test {

namespace {

Id require_id(const Document& document, std::string_view id) {
    const std::optional<Id> found = document.find(id);
    if (!found) {
        check(false, "document.find(id)", __LINE__);
        throw std::runtime_error("pipeline fixture node is missing");
    }
    return *found;
}

Id require_parent(const Document& document, Id node) {
    const std::optional<Id> parent = document.parent(node);
    if (!parent) {
        check(false, "document.parent(node)", __LINE__);
        throw std::runtime_error("pipeline fixture parent is missing");
    }
    return *parent;
}

}  // namespace

void test_grouping(Pipeline& pipeline) {
    // A group takes the place of the first node it takes - standing where that node
    // stood, before the first sibling after it that is not taken itself - and
    // holds the rest in the order the command wrote them.
    CHECK(pipeline.document.find("layer").has_value());
    const Id box_node = require_id(pipeline.document, "box");
    const Id ruler_node = require_id(pipeline.document, "ruler");
    // Keep the group below the root: a root-level group is deliberately not ungroupable.
    CHECK(pipeline.planner.dispatch(AddTo{SvgIdRef{"layer"}, SvgIdRef{"box"}}).ok());
    const Id level = require_parent(pipeline.document, box_node);
    const std::vector<Id> before = child_ids(pipeline.document, level);
    CHECK(pipeline.planner.dispatch(Group{"pair", {SvgIdRef{"box"}, SvgIdRef{"ruler"}}}).ok());
    const Id pair = require_id(pipeline.document, "pair");
    CHECK(pipeline.document.parent(pair) == level);
    CHECK(child_ids(pipeline.document, pair) == std::vector<Id>({box_node, ruler_node}));
    CHECK(pipeline.document.parent(box_node) == pair);
    CHECK(pipeline.document.parent(ruler_node) == pair);

    // the group stands in the place the first node had, and the nodes that
    // were not taken keep their order around it
    std::vector<Id> with_group = before;
    *std::ranges::find(with_group, box_node) = pair;
    std::erase(with_group, ruler_node);
    CHECK(child_ids(pipeline.document, level) == with_group);

    // ungroup gives the members back the group's place, keeping their own
    // order, and the node that stood after the group still stands after them
    CHECK(pipeline.planner.dispatch(Ungroup{SvgIdRef{"pair"}}).ok());
    CHECK(pipeline.document.find("pair") == std::nullopt);
    const auto pair_position = std::ranges::find(with_group, pair);
    const auto pair_index = static_cast<std::ptrdiff_t>(
        std::distance(with_group.begin(), pair_position));
    std::vector<Id> released = with_group;
    released.erase(released.begin() + pair_index);
    released.insert(released.begin() + pair_index, {box_node, ruler_node});
    CHECK(child_ids(pipeline.document, level) == released);
}

void test_order(Pipeline& pipeline) {
    // SVG paints later children on top, so the last child is the front.
    const Id box_node = require_id(pipeline.document, "box");
    const Id level = require_parent(pipeline.document, box_node);
    CHECK(happened_with<event::MovedToFront>(pipeline.planner.dispatch(Front{SvgIdRef{"box"}})));
    CHECK(child_ids(pipeline.document, level).back() == box_node);
    CHECK(happened_with<event::AlreadyFront>(pipeline.planner.dispatch(Front{SvgIdRef{"box"}})));
    CHECK(happened_with<event::MovedToBack>(pipeline.planner.dispatch(Back{SvgIdRef{"box"}})));
    CHECK(child_ids(pipeline.document, level).front() == box_node);
    CHECK(happened_with<event::AlreadyBack>(pipeline.planner.dispatch(Back{SvgIdRef{"box"}})));
    const Outcome rootless_order = pipeline.planner.dispatch(Back{RootRef{}});
    CHECK(!rootless_order.ok());
    CHECK(refused_with<fault::RootHasNoSiblings>(rootless_order));

    // A group of nothing, and a name that is taken, are both refused
    CHECK(!pipeline.planner.dispatch(Group{"empty", {}}).ok());
    CHECK(!pipeline.planner.dispatch(Group{"box", {SvgIdRef{"box"}}}).ok());
    CHECK(!pipeline.planner.dispatch(CreateCircle{"box", units(0), units(0), units(1), std::nullopt}).ok());
}

void test_set_x(Pipeline& pipeline) {
    // --- setting one attribute ---

    // A set is one named field and one transaction: the node keeps its place and its
    // children, and the whole edit goes back with one undo.
    const std::size_t set_depth = pipeline.document.depth();
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::X>{SvgIdRef{"box"}, units(7)}).ok());
    CHECK(pipeline.document.depth() == set_depth + 1);
    const Outcome after_set_x = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
    CHECK(std::holds_alternative<NodeView>(after_set_x.view()));
    if (std::holds_alternative<NodeView>(after_set_x.view())) {
        const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(after_set_x.view()).shape);
        CHECK(geometry.has_value());
        if (geometry) CHECK(to_text(geometry->x) == "7");
    }
}

void test_undo_set_x(Pipeline& pipeline) {
    CHECK(pipeline.planner.dispatch(Undo{}).ok());
    const Outcome after_undo_set = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
    if (std::holds_alternative<NodeView>(after_undo_set.view())) {
        const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(after_undo_set.view()).shape);
        if (geometry) CHECK(to_text(geometry->x) != "7");
    }
    CHECK(pipeline.planner.dispatch(Redo{}).ok());
}

void test_set_refusals(Pipeline& pipeline) {
    const Outcome negative_w =
        pipeline.planner.dispatch(Set<svg_editor::edit_field::W>{SvgIdRef{"box"}, Length{-1.0F, Length::Unit::UserUnit}});
    CHECK(!negative_w.ok());
    CHECK(refused_with<fault::NegativeDimension>(negative_w));
    const Outcome zero_root_width = pipeline.planner.dispatch(Set<svg_editor::edit_field::Width>{RootRef{}, Length{0.0F, Length::Unit::UserUnit}});
    CHECK(!zero_root_width.ok());
    CHECK(refused_with<fault::NonPositiveCanvas>(zero_root_width));
    const Outcome unknown_w = pipeline.planner.dispatch(Set<svg_editor::edit_field::W>{SvgIdRef{"layer"}, Length{-1.0F, Length::Unit::UserUnit}});
    CHECK(!unknown_w.ok());
    CHECK(refused_with<fault::UnknownAttribute>(unknown_w));
}

void test_set_paint(Pipeline& pipeline) {
    // paint, class and stroke width are fields of the element itself
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Fill>{SvgIdRef{"box"}, Paint{Color{Color::RGB{0, 255, 0}}}}).ok());
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Class>{SvgIdRef{"box"}, "highlight"}).ok());
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::StrokeWidth>{SvgIdRef{"box"}, units(2)}).ok());
}

void test_paint_values(Pipeline& pipeline) {
    const Outcome painted = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
    CHECK(std::holds_alternative<NodeView>(painted.view()));
    if (std::holds_alternative<NodeView>(painted.view())) {
        const ElementShape& element = std::get<ElementShape>(std::get<NodeView>(painted.view()).shape);
        CHECK(element.identity_attr.class_ == "highlight");
        CHECK(element.paint_attr.fill.has_value());
        const std::optional<LengthPercentage> stroke_width =
            present_length_percentage(element.paint_attr.stroke_width);
        CHECK(stroke_width.has_value());
        if (stroke_width) CHECK(to_text(*stroke_width) == "2");
        if (element.paint_attr.fill) {
            CHECK(std::holds_alternative<Color>(*element.paint_attr.fill));
            if (std::holds_alternative<Color>(*element.paint_attr.fill)) {
                const Color& colour = std::get<Color>(*element.paint_attr.fill);
                CHECK(std::holds_alternative<Color::RGB>(colour.specific));
            }
        }
    }
}

void test_transform_attr(Pipeline& pipeline) {
    // the transform is one attribute, and `none` clears it
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"layer"}, translated(units(5), units(6))}).ok());
    const Outcome transformed = pipeline.planner.dispatch(Show{SvgIdRef{"layer"}});
    if (std::holds_alternative<NodeView>(transformed.view())) {
        const NodeView& node_view = std::get<NodeView>(transformed.view());
        CHECK(transform_text(node_view.transform) == "translate(5 6)");
        CHECK(to_text(node_view.transform.e) == "5");
        CHECK(to_text(node_view.transform.f) == "6");
    }
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Transform>{SvgIdRef{"layer"}, Transform{}}).ok());
    const Outcome cleared = pipeline.planner.dispatch(Show{SvgIdRef{"layer"}});
    if (std::holds_alternative<NodeView>(cleared.view())) {
        CHECK(is_identity(std::get<NodeView>(cleared.view()).transform));
    }
}

std::optional<Container::SVG> root_canvas(Pipeline& pipeline) {
    const std::optional<Node> root_payload =
        pipeline.document.node(pipeline.document.root());
    if (!root_payload) return std::nullopt;
    const Container& container =
        std::get<Container>(std::get<SVGNode>(*root_payload).data);
    if (!std::holds_alternative<Container::SVG>(container.specific)) {
        return std::nullopt;
    }
    return std::get<Container::SVG>(container.specific);
}

void check_canvas_width(Pipeline& pipeline) {
    const std::optional<Container::SVG> canvas = root_canvas(pipeline);
    CHECK(canvas.has_value());
    if (!canvas) return;
    const std::optional<LengthPercentage> width =
        present_length_percentage(canvas->width);
    CHECK(width.has_value());
    if (width) CHECK(to_text(*width) == "1024");
}

void test_set_root_width(Pipeline& pipeline) {
    // `width` is the root element's canvas; `w` is a rect's side, and neither node has
    // the other's attribute
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Width>{RootRef{}, units(1024)}).ok());
    check_canvas_width(pipeline);
}

void test_set_rect_width(Pipeline& pipeline) {
    // `width` is the SVG spelling of a rect's side too; `w` is the short form
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Width>{SvgIdRef{"box"}, units(11)}).ok());
    const Outcome widened_rect = pipeline.planner.dispatch(Show{SvgIdRef{"box"}});
    if (std::holds_alternative<NodeView>(widened_rect.view())) {
        const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(widened_rect.view()).shape);
        if (geometry) CHECK(to_text(geometry->w) == "11");
    }
}

void test_unknown_attrs(Pipeline& pipeline) {
    const Outcome unknown_on_circle = pipeline.planner.dispatch(Set<svg_editor::edit_field::X>{SvgIdRef{"c1"}, units(1)});
    CHECK(!unknown_on_circle.ok());
    CHECK(refused_with<fault::UnknownAttribute>(unknown_on_circle));
    if (refused_with<fault::UnknownAttribute>(unknown_on_circle)) {
        CHECK(std::get<fault::UnknownAttribute>(unknown_on_circle.refusal()).name == "x");
    }
    const Outcome unknown_on_rect = pipeline.planner.dispatch(Set<svg_editor::edit_field::Cx>{SvgIdRef{"box"}, units(1)});
    CHECK(!unknown_on_rect.ok());
    CHECK(refused_with<fault::UnknownAttribute>(unknown_on_rect));
    if (refused_with<fault::UnknownAttribute>(unknown_on_rect)) {
        CHECK(std::get<fault::UnknownAttribute>(unknown_on_rect.refusal()).name == "cx");
    }
    CHECK(!pipeline.planner.dispatch(Set<svg_editor::edit_field::Fill>{SvgIdRef{"nothing"}, Paint{Color{Color::None{}}}}).ok());
}

void test_set_text(Pipeline& pipeline) {
    // A text's content is character data in a child, and `text` updates the element's words
    // whether it is named by the element or by the child's own handle.
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Text>{SvgIdRef{"title"}, "hello again"}).ok());
    const Outcome reworded = pipeline.planner.dispatch(Show{SvgIdRef{"title"}});
    CHECK(std::holds_alternative<NodeView>(reworded.view()));
    if (std::holds_alternative<NodeView>(reworded.view())) {
        CHECK(std::get<NodeView>(reworded.view()).text == "hello again");
    }
}

void test_text_content_direct(Pipeline& pipeline) {
    const Id title = require_id(pipeline.document, "title");
    const std::vector<Id> inside = child_ids(pipeline.document, title);
    CHECK(inside.size() == 1);
    if (inside.size() == 1) {
        CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Text>{HandleRef{inside.front()}, "direct words"}).ok());
        const Outcome direct = pipeline.planner.dispatch(Show{SvgIdRef{"title"}});
        if (std::holds_alternative<NodeView>(direct.view())) {
            CHECK(std::get<NodeView>(direct.view()).text == "direct words");
        }
    }
}

void test_text_alias(Pipeline& pipeline) {
    const Outcome text_on_rect = pipeline.planner.dispatch(Set<svg_editor::edit_field::Text>{SvgIdRef{"box"}, "not a text"});
    CHECK(!text_on_rect.ok());
    CHECK(refused_with<fault::UnknownAttribute>(text_on_rect));
    if (refused_with<fault::UnknownAttribute>(text_on_rect)) {
        CHECK(std::get<fault::UnknownAttribute>(text_on_rect.refusal()).name == "text");
    }
    CHECK(pipeline.planner.dispatch(Set<svg_editor::edit_field::Content>{SvgIdRef{"title"}, "legacy alias"}).ok());
}

}  // namespace pipeline_test
