#include "pipeline_test_shared.hh"

namespace pipeline_test {

void test_cycles(Pipeline& pipeline) {
    // A container cannot be moved under a group that would already be inside it.
    CHECK(pipeline.planner.dispatch(CreateGroup{"inner", SvgIdRef{"layer"}}).ok());
    const Outcome add_cycle = pipeline.planner.dispatch(AddTo{SvgIdRef{"inner"}, SvgIdRef{"layer"}});
    CHECK(!add_cycle.ok());
    CHECK(refused_with<fault::CannotAddToOwnDescendant>(add_cycle));
    const Outcome group_cycle = pipeline.planner.dispatch(Group{"cycle", {SvgIdRef{"inner"}, SvgIdRef{"layer"}}});
    CHECK(!group_cycle.ok());
    CHECK(refused_with<fault::CannotGroupIntoOwnDescendant>(group_cycle));
    const Outcome group_duplicate = pipeline.planner.dispatch(Group{"again", {SvgIdRef{"box"}, SvgIdRef{"box"}}});
    CHECK(!group_duplicate.ok());
    CHECK(refused_with<fault::DuplicateGroupMember>(group_duplicate));
}

void test_canvas_checkpoint(Pipeline& pipeline) {
    // The canvas is the root element's own size, and setting it is a checkpoint: the
    // frame behind the drawing is what the pipeline.document is now, so nothing before it can
    // be undone.
    const Outcome before_canvas = pipeline.planner.dispatch(ShowHistory{});
    CHECK(before_canvas.ok());
    CHECK(pipeline.planner.dispatch(
              SetCanvas{maybe_length_percentage(Length{1024.0F, Length::Unit::UserUnit}), Unset{}})
              .ok());
    CHECK(pipeline.document.depth() == 0);
    CHECK(!pipeline.document.can_undo());
    CHECK(pipeline.document.undo_barred_by_io());
    if (std::holds_alternative<HistoryView>(before_canvas.view())) {
        const HistoryView& history = std::get<HistoryView>(before_canvas.view());
        CHECK(history.cursor.get().depth == 0);
        CHECK(history.entries.get().empty());
    }
}

const SVGNode* element_of(const std::optional<Node>& payload) {
    return payload ? std::get_if<SVGNode>(&*payload) : nullptr;
}

const Container* container_of(const SVGNode* element) {
    return element ? std::get_if<Container>(&element->data) : nullptr;
}

const Container::SVG* svg_of(const Container* container) {
    return container ? std::get_if<Container::SVG>(&container->specific)
                     : nullptr;
}

std::optional<Container::SVG> canvas_of(const Pipeline& pipeline) {
    const std::optional<Node> root =
        pipeline.document.node(pipeline.document.root());
    const SVGNode* element = element_of(root);
    const Container* container = container_of(element);
    const Container::SVG* canvas = svg_of(container);
    return canvas == nullptr ? std::nullopt
                             : std::optional<Container::SVG>{*canvas};
}

void check_canvas_size(const Container::SVG& canvas, std::string_view width_text,
                       std::string_view height_text) {
    const std::optional<LengthPercentage> width =
        present_length_percentage(canvas.width);
    const std::optional<LengthPercentage> height =
        present_length_percentage(canvas.height);
    CHECK(width.has_value());
    CHECK(height.has_value());
    if (width) CHECK(to_text(*width) == width_text);
    if (height) CHECK(to_text(*height) == height_text);
}

void test_canvas_payload(Pipeline& pipeline) {
    const std::optional<Container::SVG> canvas = canvas_of(pipeline);
    CHECK(canvas.has_value());
    if (!canvas) return;
    check_canvas_size(*canvas, "1024", "600");
}

void test_save(Pipeline& pipeline) {
    // `save` writes where the pipeline.document was read from unless it is given a path of its
    // own, and a pipeline.document that came from nowhere has no such path.
    const Outcome nowhere = pipeline.planner.dispatch(Save{std::nullopt});
    CHECK(!nowhere.ok());
    CHECK(nowhere.kind == Kind::Context);
    CHECK(refused_with<fault::MissingSourcePath>(nowhere));
    CHECK(pipeline.document.depth() == 0);  // and a save that failed is not a checkpoint

    const std::filesystem::path save_directory = std::filesystem::temp_directory_path() / "svg_editor_pipeline";
    std::filesystem::create_directories(save_directory);
    const std::string save_path = (save_directory / "pipeline_out.svg").string();
    CHECK(pipeline.planner.dispatch(CreateGroup{"saved-layer"}).ok());
    const Outcome before_save = pipeline.planner.dispatch(ShowHistory{});
    CHECK(before_save.ok());
    CHECK(pipeline.document.depth() == 1);
    const Outcome saved = pipeline.planner.dispatch(Save{save_path});
    CHECK(saved.ok());
    CHECK(happened_with<event::Saved>(saved));
    if (happened_with<event::Saved>(saved)) {
        CHECK(std::get<event::Saved>(saved.event()).elements == pipeline.document.element_count());
    }
    if (std::holds_alternative<HistoryView>(before_save.view())) {
        const HistoryView& history = std::get<HistoryView>(before_save.view());
        CHECK(history.cursor.get().depth == 0);
        CHECK(history.entries.get().empty());
    }
    const Outcome undo_at_save = pipeline.planner.dispatch(Undo{});
    CHECK(!undo_at_save.ok());
    CHECK(refused_with<fault::UndoAfterIo>(undo_at_save));
}

void test_reinitialize(Pipeline& pipeline) {
    // `init` replaces the pipeline.document instead of editing it: the tree, the history, the
    // file behind it and the canvas all start over, and the canvas it names is what
    // the new root carries.
    const Outcome fresh = pipeline.planner.dispatch(
        Init{maybe_length_percentage(Length{400.0F, Length::Unit::UserUnit}), Unset{}});
    CHECK(fresh.ok());
    CHECK(fresh.kind == Kind::Context);
    CHECK(child_ids(pipeline.document, pipeline.document.root()).empty());
    CHECK(pipeline.document.find("box") == std::nullopt);
    CHECK(pipeline.document.depth() == 0);
    CHECK(!pipeline.document.can_undo());
    CHECK(pipeline.document.undo_barred_by_io());
    const std::optional<Container::SVG> canvas = canvas_of(pipeline);
    CHECK(canvas.has_value());
    if (!canvas) return;
    check_canvas_size(*canvas, "400", "600");  // the side left out
}

void test_top_level_ungroup(Pipeline& pipeline) {
    // A group directly under <svg> is a top-level container; it cannot be ungrouped
    // into the root. A childless group below that level is still a valid group, and
    // ungrouping it removes it without pretending it was a composite shape.
    CHECK(pipeline.planner.dispatch(CreateGroup{"scene"}).ok());
    CHECK(pipeline.planner.dispatch(CreateRect{"inside", units(0), units(0), units(1), units(1), std::nullopt,
                                            SvgIdRef{"scene"}, true})
              .ok());
    const std::optional<Id> scene = pipeline.document.find("scene");
    const std::optional<Id> inside = pipeline.document.find("inside");
    CHECK(scene.has_value());
    CHECK(inside.has_value());
    const Outcome top_child = pipeline.planner.dispatch(Ungroup{SvgIdRef{"scene"}});
    CHECK(!top_child.ok());
    CHECK(refused_with<fault::CannotUngroupTopLevelContainer>(top_child));
    if (scene && inside) {
        CHECK(pipeline.document.parent(*inside) == scene);
    }

    CHECK(pipeline.planner.dispatch(CreateGroup{"outer"}).ok());
    CHECK(pipeline.planner.dispatch(CreateGroup{"empty", SvgIdRef{"outer"}}).ok());
    const Outcome empty_ungroup = pipeline.planner.dispatch(Ungroup{SvgIdRef{"empty"}});
    CHECK(empty_ungroup.ok());
    CHECK(pipeline.document.find("empty") == std::nullopt);
    CHECK(pipeline.document.find("outer").has_value());
}

std::optional<Shape::Rect> named_rect(Pipeline& pipeline, std::string_view id) {
    const std::optional<Id> handle = pipeline.document.find(id);
    if (!handle) return std::nullopt;
    const std::optional<Node> payload = pipeline.document.node(*handle);
    if (!payload) return std::nullopt;
    return rect_of(*payload);
}

void check_overflow_width(Pipeline& pipeline) {
    if (const std::optional<Shape::Rect> geometry =
            named_rect(pipeline, "huge")) {
        CHECK(numeric_value(geometry->w) == 3.0e38F);
    }
}

void test_nonfinite(Pipeline& pipeline) {
    // A typed instruction cannot smuggle a non-finite value past the front-end parser:
    // the Editor refuses it too. A finite value may still overflow when scaled, and a
    // refused scale leaves the node exactly as it was.
    const Outcome nan_rect =
        pipeline.planner.dispatch(CreateRect{"nan-rect", Length{std::numeric_limits<float>::quiet_NaN(),
                                                              Length::Unit::UserUnit},
                                           units(0), units(1), units(1), std::nullopt});
    CHECK(!nan_rect.ok());
    CHECK(refused_with<fault::NonFiniteValue>(nan_rect));

    const Outcome huge = pipeline.planner.dispatch(
        CreateRect{"huge", units(3.0e38F), units(0), units(3.0e38F), units(1), std::nullopt});
    CHECK(huge.ok());
    const Outcome overflow =
        pipeline.planner.dispatch(ScaleBy{SvgIdRef{"huge"}, 2.0F, EditTarget::Params, EditScope::Restrict});
    CHECK(!overflow.ok());
    CHECK(refused_with<fault::NonFiniteValue>(overflow));
    check_overflow_width(pipeline);
}

}  // namespace pipeline_test
