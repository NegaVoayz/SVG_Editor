// The pipeline end to end, from the side a front end drives it: a structured
// instruction goes in at the Planner, and a view, a change or a context change comes
// back out. A view comes back as data - turning it into words is the front end's job,
// which the cli tests cover - and parsing is not in here either.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Planner.hh"
#include "Protocol.hh"

namespace {

int failures = 0;

std::vector<Id> child_ids(const Document& document, Id parent) {
    return document.children(parent) | std::ranges::to<std::vector<Id>>();
}

// The view vocabulary deliberately cannot expose Model's storage links.
static_assert(!Linked<ElementShape>);
static_assert(!Linked<ContainerShape>);
static_assert(!Linked<TextShape>);
static_assert(!Linked<CharacterView>);

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

LengthPercentage units(float value) { return Length{value, Length::Unit::UserUnit}; }

std::optional<Shape::Rect> rect_of(const ElementShape& element) {
    if (!std::holds_alternative<Shape>(element.data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(element.data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) return std::nullopt;
    return std::get<Shape::Rect>(shape.specific);
}

std::optional<Shape::Rect> rect_of(const NodeShape& shape) {
    if (std::holds_alternative<ElementShape>(shape)) return rect_of(std::get<ElementShape>(shape));
    return std::nullopt;
}

std::optional<Shape::Rect> rect_of(const Node& payload) {
    if (!std::holds_alternative<SVGNode>(payload)) return std::nullopt;
    const SVGNode& element = std::get<SVGNode>(payload);
    if (!std::holds_alternative<Shape>(element.data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(element.data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) return std::nullopt;
    return std::get<Shape::Rect>(shape.specific);
}

// The row of one element of a tree view, found by its SVG id.
std::optional<ElementShape> node_in(const Outcome& outcome, std::string_view svg_id) {
    if (!std::holds_alternative<TreeView>(outcome.view())) return std::nullopt;
    for (const TreeRow& row : std::get<TreeView>(outcome.view()).rows) {
        if (row.shape.identity_attr.id == svg_id) return row.shape;
    }
    return std::nullopt;
}

std::optional<Transform> transform_in(const Outcome& outcome, std::string_view svg_id) {
    if (!std::holds_alternative<TreeView>(outcome.view())) return std::nullopt;
    for (const TreeRow& row : std::get<TreeView>(outcome.view()).rows) {
        if (row.shape.identity_attr.id == svg_id) return row.transform;
    }
    return std::nullopt;
}

template<typename Failure>
bool refused_with(const Outcome& outcome) {
    return !outcome.ok() && std::holds_alternative<Failure>(outcome.refusal());
}

template<typename Happening>
bool happened_with(const Outcome& outcome) {
    return outcome.ok() && std::holds_alternative<Event>(outcome.result) &&
           std::holds_alternative<Happening>(std::get<Event>(outcome.result));
}

std::optional<TouchedKind> kind_of(const TouchedNodes& touched, Id id) {
    for (const TouchedNode& change : touched) {
        if (change.node == id) return change.kind;
    }
    return std::nullopt;
}

// The backend exposes one level at a time. Pipeline tests retain their whole-tree
// assertions by explicitly walking those two read intents here.
Outcome show_tree(Planner& planner, const NodeRef& start) {
    const Outcome shown = planner.dispatch(Show{start});
    if (!shown.ok()) return shown;
    const auto* root = std::get_if<NodeView>(&shown.view());
    if (root == nullptr || !std::holds_alternative<ElementShape>(root->shape)) {
        return refused(Kind::View, fault::InternalError{});
    }

    TreeView tree;
    Outcome failure = shown;
    const auto append = [&](auto&& self, Id node, const NodeShape& shape,
                            const std::string& text, Transform transform,
                            std::size_t depth, bool last) -> bool {
        if (!std::holds_alternative<ElementShape>(shape)) return true;
        tree.rows.push_back(TreeRow{
            depth, last, node, std::get<ElementShape>(shape), text, transform});

        const Outcome children =
            planner.dispatch(ShowChildren{NodeRef{HandleRef{node}}});
        if (!children.ok()) {
            failure = children;
            return false;
        }
        const auto* view = std::get_if<ChildrenView>(&children.view());
        if (view == nullptr) return true;
        std::vector<const ChildView*> elements;
        for (const ChildView& child : view->children) {
            if (std::holds_alternative<ElementShape>(child.shape)) {
                elements.push_back(&child);
            }
        }
        for (std::size_t index = 0; index < elements.size(); ++index) {
            const ChildView& child = *elements[index];
            if (!self(self, child.node, child.shape, child.text,
                      child.transform, depth + 1,
                      index + 1 == elements.size())) {
                return false;
            }
        }
        return true;
    };
    if (!append(append, root->node, root->shape, root->text, root->transform,
                0, true)) {
        return failure;
    }
    return viewed(Kind::View, View{std::move(tree)});
}

std::optional<Color> fill_of(const ElementShape& element) {
    const std::optional<Paint>& paint = element.paint_attr.fill;
    if (!paint || !std::holds_alternative<Color>(*paint)) return std::nullopt;
    return std::get<Color>(*paint);
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    Document document;
    Editor editor{document};
    FileSystem file_system{document};
    Planner planner{document, editor, file_system};

    // Before `init` or `read` there is no root, so every route that needs a document
    // refuses with the same sentence.
    const Outcome before_init = show_tree(planner, RootRef{});
    CHECK(!before_init.ok());
    CHECK(!planner.dispatch(ShowChildren{RootRef{}}).ok());
    CHECK(before_init.kind == Kind::View);
    CHECK(refused_with<fault::NoDocument>(before_init));
    CHECK(refused_with<fault::NoDocument>(
        planner.dispatch(HasChanged{SvgIdRef{"nothing"}})));
    const Outcome change_before_init = planner.dispatch(Create{CreateGroup{"early"}});
    CHECK(!change_before_init.ok());
    CHECK(change_before_init.kind == Kind::Change);
    CHECK(refused_with<fault::NoDocument>(change_before_init));
    CHECK(refused_with<fault::NoDocument>(planner.dispatch(Save{std::nullopt})));
    CHECK(!document.has_document());

    // `read` is allowed without a document; a read that fails leaves the absence alone.
    const Outcome read_before_init = planner.dispatch(Read{"no-such-file.svg"});
    CHECK(!read_before_init.ok());
    CHECK(refused_with<fault::CannotReadFile>(read_before_init));
    CHECK(!document.has_document());

    const Outcome bad_init = planner.dispatch(Init{
        maybe_length_percentage(Length{-5.0F, Length::Unit::UserUnit}),
        maybe_length_percentage(Length{600.0F, Length::Unit::UserUnit})});
    CHECK(!bad_init.ok());
    CHECK(bad_init.kind == Kind::Context);
    CHECK(refused_with<fault::NonPositiveCanvas>(bad_init));
    CHECK(!document.has_document());

    // `init` is the context instruction that makes the first root.
    CHECK(planner.dispatch(Init{}).ok());
    const Outcome undo_at_init = planner.dispatch(Undo{});
    CHECK(!undo_at_init.ok());
    CHECK(refused_with<fault::UndoAfterIo>(undo_at_init));

    const Outcome zero_canvas = planner.dispatch(
        SetCanvas{maybe_length_percentage(Length{0.0F, Length::Unit::UserUnit}), Unset{}});
    CHECK(!zero_canvas.ok());
    CHECK(refused_with<fault::NonPositiveCanvas>(zero_canvas));
    const Outcome negative_rect =
        planner.dispatch(Create{CreateRect{"negative", units(0), units(0), Length{-1.0F, Length::Unit::UserUnit},
                                          units(1), std::nullopt}});
    CHECK(!negative_rect.ok());
    CHECK(refused_with<fault::NegativeDimension>(negative_rect));
    CHECK(document.find("negative") == std::nullopt);

    // a view is served by reading the tree and hands back what it read
    const Outcome empty_view = show_tree(planner, RootRef{});
    CHECK(empty_view.ok());
    CHECK(empty_view.kind == Kind::View);
    CHECK(std::holds_alternative<TreeView>(empty_view.view()));
    if (std::holds_alternative<TreeView>(empty_view.view())) {
        const TreeView& view = std::get<TreeView>(empty_view.view());
        CHECK(view.rows.size() == 1);
        CHECK(view.rows[0].depth == 0);
        CHECK(view.rows[0].node == document.root());
    }

    // a change goes through the Editor, and one instruction is one transaction
    const Outcome created = planner.dispatch(Create{CreateGroup{"layer"}});
    CHECK(created.ok());
    CHECK(created.kind == Kind::Change);
    CHECK(happened_with<event::Created>(created));
    CHECK(child_ids(document, document.root()).size() == 1);
    CHECK(document.find("layer").has_value());
    const std::size_t depth_before_change_check = document.depth();
    const Outcome new_layer_change =
        planner.dispatch(HasChanged{SvgIdRef{"layer"}});
    CHECK(new_layer_change.ok());
    CHECK(new_layer_change.kind == Kind::View);
    if (std::holds_alternative<ChangeView>(new_layer_change.view())) {
        const ChangeView& change = std::get<ChangeView>(new_layer_change.view());
        CHECK(!change.changed);
        CHECK(std::holds_alternative<SvgIdRef>(change.node));
    }
    CHECK(document.depth() == depth_before_change_check);

    const Outcome shape = planner.dispatch(
        Create{CreateRect{"box", units(0), units(0), units(10), units(10), Color{Color::RGB{255, 0, 0}}}});
    CHECK(shape.ok());
    CHECK(child_ids(document, document.root()).size() == 2);
    const Outcome root_children = planner.dispatch(ShowChildren{RootRef{}});
    CHECK(root_children.ok());
    CHECK(std::holds_alternative<ChildrenView>(root_children.view()));
    if (std::holds_alternative<ChildrenView>(root_children.view())) {
        const ChildrenView& view = std::get<ChildrenView>(root_children.view());
        CHECK(view.children.size() == 2);
        CHECK(view.children[0].node == document.find("layer"));
        CHECK(view.children[1].node == document.find("box"));
    }

    // addto re-parents the shape, and move only changes its geometry
    const Outcome attached = planner.dispatch(AddTo{SvgIdRef{"layer"}, SvgIdRef{"box"}});
    CHECK(attached.ok());
    const Outcome moved =
        planner.dispatch(Move{SvgIdRef{"box"}, units(5), units(5), EditTarget::Params, EditScope::Restrict});
    CHECK(moved.ok());
    const std::size_t depth_before_changed_box = document.depth();
    const Outcome changed_box = planner.dispatch(HasChanged{SvgIdRef{"box"}});
    CHECK(changed_box.ok());
    if (std::holds_alternative<ChangeView>(changed_box.view())) {
        CHECK(std::get<ChangeView>(changed_box.view()).changed);
    }
    CHECK(document.depth() == depth_before_changed_box);
    CHECK(refused_with<fault::MissingShape>(
        planner.dispatch(HasChanged{SvgIdRef{"nothing"}})));

    const Outcome found = planner.dispatch(Show{SvgIdRef{"layer"}});
    CHECK(found.ok());
    CHECK(found.kind == Kind::View);
    CHECK(std::holds_alternative<NodeView>(found.view()));
    if (std::holds_alternative<NodeView>(found.view())) {
        const NodeView& view = std::get<NodeView>(found.view());
        CHECK(view.node == document.find("layer"));
        CHECK(view.parent.has_value());
        if (view.parent) CHECK(view.parent->node == document.root());
    }
    const Outcome shown_box = planner.dispatch(Show{SvgIdRef{"box"}});
    CHECK(std::holds_alternative<NodeView>(shown_box.view()));
    if (std::holds_alternative<NodeView>(shown_box.view())) {
        const NodeView& view = std::get<NodeView>(shown_box.view());
        CHECK(view.parent.has_value());
        if (view.parent) CHECK(view.parent->node == document.find("layer"));
    }
    CHECK(!planner.dispatch(Show{SvgIdRef{"nothing"}}).ok());

    // the tree view is the tree: a row per node, with its depth and its payload
    const Outcome tree = show_tree(planner, RootRef{});
    CHECK(tree.ok());
    CHECK(std::holds_alternative<TreeView>(tree.view()));
    if (std::holds_alternative<TreeView>(tree.view())) {
        const std::vector<TreeRow>& rows = std::get<TreeView>(tree.view()).rows;
        CHECK(rows.size() == 3);
        CHECK(rows[0].node == document.root());
        CHECK(rows[1].node == document.find("layer"));
        CHECK(rows[1].depth == 1);
        CHECK(rows[2].node == document.find("box"));
        CHECK(rows[2].depth == 2);
        // the drawing needs to know which rows are the last child of their parent
        CHECK(rows[1].last);
        CHECK(rows[2].last);
    }

    // and a subtree view is rooted where it was asked to be
    const Outcome inside_layer = show_tree(planner, SvgIdRef{"layer"});
    CHECK(inside_layer.ok());
    if (std::holds_alternative<TreeView>(inside_layer.view())) {
        const std::vector<TreeRow>& rows = std::get<TreeView>(inside_layer.view()).rows;
        CHECK(rows.size() == 2);
        CHECK(rows[0].node == document.find("layer"));
        CHECK(rows[0].depth == 0);
    }
    CHECK(!show_tree(planner, SvgIdRef{"nothing"}).ok());

    const std::optional<ElementShape> box_row = node_in(tree, "box");
    CHECK(box_row.has_value());
    if (box_row) {
        const std::optional<Shape::Rect> geometry = rect_of(*box_row);
        CHECK(geometry.has_value());
        if (geometry) {
            CHECK(to_text(geometry->x) == "5");
            CHECK(to_text(geometry->w) == "10");
        }
        const std::optional<Color> fill = fill_of(*box_row);
        CHECK(fill.has_value());
        if (fill) CHECK(std::holds_alternative<Color::RGB>(fill->specific));
    }

    // One undo step is one instruction, in order: the move first, then the addto that
    // put the shape under the group, then the create that made it.
    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(child_ids(document, document.root()).size() == 2);
    const std::optional<Id> box_before_undo = document.find("box");
    const Outcome undo_create = planner.dispatch(Undo{});
    CHECK(undo_create.ok());
    CHECK(happened_with<event::Undone>(undo_create));
    if (box_before_undo && happened_with<event::Undone>(undo_create)) {
        const event::Undone& undone = std::get<event::Undone>(undo_create.event());
        CHECK(kind_of(undone.touched, *box_before_undo) == TouchedKind::Remove);
        CHECK(undone.original.has_value());
        if (undone.original) CHECK(std::holds_alternative<event::Created>(*undone.original));
    }
    CHECK(document.find("box") == std::nullopt);
    CHECK(child_ids(document, document.root()).size() == 1);

    const Outcome redo_create = planner.dispatch(Redo{});
    CHECK(redo_create.ok());
    CHECK(happened_with<event::Redone>(redo_create));
    if (happened_with<event::Redone>(redo_create)) {
        const event::Redone& redone = std::get<event::Redone>(redo_create.event());
        CHECK(redone.original.has_value());
        if (redone.original) CHECK(std::holds_alternative<event::Created>(*redone.original));
    }
    CHECK(document.find("layer").has_value());
    CHECK(document.find("box").has_value());
    CHECK(child_ids(document, document.root()).size() == 2);

    // a context change is the Model's file layer: a missing file and a file that is not
    // valid SVG are both refused as structured context failures
    const Outcome missing = planner.dispatch(Read{"no-such-file.svg"});
    CHECK(!missing.ok());
    CHECK(missing.kind == Kind::Context);
    CHECK(refused_with<fault::CannotReadFile>(missing));

    const Outcome unparsed = planner.dispatch(Read{std::string(SVG_EDITOR_SOURCE_DIR) + "/docs/Structure.md"});
    CHECK(!unparsed.ok());
    CHECK(unparsed.kind == Kind::Context);
    CHECK(refused_with<fault::InvalidSvg>(unparsed));

    // A reference that names nothing is refused by the layer that owns the write path,
    // and the document is left exactly as it was.
    const Outcome bad_handle = planner.dispatch(Move{HandleRef{9999}, units(1), units(1)});
    CHECK(!bad_handle.ok());
    CHECK(bad_handle.kind == Kind::Change);
    CHECK(refused_with<fault::MissingShape>(bad_handle));

    const Outcome bad_name = planner.dispatch(Delete{SvgIdRef{"nothing"}});
    CHECK(!bad_name.ok());
    CHECK(refused_with<fault::MissingShape>(bad_name));

    // and so is what the model refuses to do with a node that does exist
    const Outcome not_a_container = planner.dispatch(AddTo{SvgIdRef{"box"}, SvgIdRef{"layer"}});
    CHECK(!not_a_container.ok());
    CHECK(refused_with<fault::NotContainer>(not_a_container));
    CHECK(child_ids(document, document.root()).size() == 2);

    const Outcome missing_container = planner.dispatch(Create{CreateGroup{"in_missing", SvgIdRef{"node9"}}});
    CHECK(!missing_container.ok());
    CHECK(refused_with<fault::MissingContainer>(missing_container));
    const Outcome shape_as_container = planner.dispatch(Create{CreateGroup{"in_shape", SvgIdRef{"box"}}});
    CHECK(!shape_as_container.ok());
    CHECK(refused_with<fault::NotContainer>(shape_as_container));

    const Outcome cannot_ungroup_shape = planner.dispatch(Ungroup{SvgIdRef{"box"}});
    CHECK(!cannot_ungroup_shape.ok());
    CHECK(refused_with<fault::CannotUngroupNonContainer>(cannot_ungroup_shape));
    const Outcome cannot_ungroup_missing = planner.dispatch(Ungroup{SvgIdRef{"missing"}});
    CHECK(!cannot_ungroup_missing.ok());
    CHECK(refused_with<fault::MissingContainer>(cannot_ungroup_missing));
    const Outcome cannot_ungroup_top = planner.dispatch(Ungroup{RootRef{}});
    CHECK(!cannot_ungroup_top.ok());
    CHECK(refused_with<fault::CannotUngroupTopLevelContainer>(cannot_ungroup_top));

    const Outcome zero_scale = planner.dispatch(ScaleBy{SvgIdRef{"box"}, 0.0F});
    CHECK(!zero_scale.ok());
    CHECK(refused_with<fault::ScaleFactorNotPositive>(zero_scale));

    const Outcome rootless = planner.dispatch(Delete{RootRef{}});
    CHECK(!rootless.ok());
    CHECK(refused_with<fault::RootCannotBeErased>(rootless));
    CHECK(document.find("layer").has_value());

    // an id that is taken is refused, and one that is free is accepted
    const Outcome taken = planner.dispatch(Create{CreateGroup{"box"}});
    CHECK(!taken.ok());
    CHECK(refused_with<fault::DuplicateId>(taken));
    CHECK(planner.dispatch(Create{CreateGroup{"other"}}).ok());

    // The undo above left box at the root. Put it back under the group so the container
    // modes have a descendant to reach.
    CHECK(planner.dispatch(AddTo{SvgIdRef{"layer"}, SvgIdRef{"box"}}).ok());

    // A container's default is cascade: its own transform is untouched and untransformed
    // descendants have their params changed.
    const Outcome first_cascade = planner.dispatch(Move{SvgIdRef{"layer"}, units(3), units(4)});
    CHECK(first_cascade.ok());
    if (happened_with<event::Moved>(first_cascade)) {
        const event::Moved& result = std::get<event::Moved>(first_cascade.event());
        CHECK(result.mode == EditMode::Cascade);
        CHECK(result.nodes == 1);
    }
    CHECK(planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(1)}).ok());
    const Outcome after_moves = show_tree(planner, RootRef{});
    const std::optional<ElementShape> moved_layer = node_in(after_moves, "layer");
    CHECK(moved_layer.has_value());
    const std::optional<Transform> moved_layer_transform = transform_in(after_moves, "layer");
    CHECK(moved_layer_transform && is_identity(*moved_layer_transform));
    const std::optional<ElementShape> moved_box = node_in(after_moves, "box");
    CHECK(moved_box.has_value());
    if (moved_box) {
        const std::optional<Shape::Rect> geometry = rect_of(*moved_box);
        CHECK(geometry.has_value());
        if (geometry) {
            CHECK(to_text(geometry->x) == "4");
            CHECK(to_text(geometry->y) == "5");
        }
    }

    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome after_both = show_tree(planner, RootRef{});
    const std::optional<ElementShape> never_moved = node_in(after_both, "box");
    CHECK(never_moved.has_value());
    if (never_moved) {
        const std::optional<Shape::Rect> geometry = rect_of(*never_moved);
        CHECK(geometry.has_value());
        if (geometry) {
            CHECK(to_text(geometry->x) == "0");
            CHECK(to_text(geometry->y) == "0");
        }
    }

    // A leaf can change either its transform or its own params, never a cascade.
    const Outcome leaf_transform =
        planner.dispatch(Move{SvgIdRef{"box"}, units(2), units(3), EditTarget::Transform});
    CHECK(leaf_transform.ok());
    {
        const Outcome transformed = planner.dispatch(Show{SvgIdRef{"box"}});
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
    CHECK(planner.dispatch(Undo{}).ok());

    // The matrix keeps the millimetre translation, and the outer scale multiplies it.
    CHECK(planner.dispatch(
              Move{SvgIdRef{"box"}, Length{1.0F, Length::Unit::Mm}, units(0), EditTarget::Transform})
              .ok());
    CHECK(planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F, EditTarget::Transform}).ok());
    {
        const Outcome chained = planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(chained.view())) {
            const Transform& transform = std::get<NodeView>(chained.view()).transform;
            CHECK(transform_text(transform) == "translate(2mm 0) scale(2 2)");
            CHECK(to_text(transform.e) == "2mm");
            CHECK(numeric_value(transform.f) == 0.0F);
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(planner.dispatch(Undo{}).ok());

    // A cascade must not write a parent-space delta into the params of a node that has
    // its own transform. The operation becomes a step in front of that transform, so a
    // 2x child still moves by exactly 1 parent unit.
    CHECK(planner.dispatch(Set{SetTransform{SvgIdRef{"box"}, scaled(2.0F, 2.0F)}}).ok());
    const Outcome through_scale = planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(0)});
    CHECK(through_scale.ok());
    if (happened_with<event::Moved>(through_scale)) {
        CHECK(std::get<event::Moved>(through_scale.event()).nodes == 1);
    }
    {
        const Outcome child = planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(child.view())) {
            const NodeView& view = std::get<NodeView>(child.view());
            const std::optional<Shape::Rect> geometry = rect_of(view.shape);
            CHECK(geometry.has_value());
            if (geometry) {
                CHECK(to_text(geometry->x) == "0");
                CHECK(to_text(geometry->y) == "0");
            }
            CHECK(transform_text(view.transform) == "translate(1 0) scale(2 2)");
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(planner.dispatch(Undo{}).ok());

    CHECK(planner.dispatch(Set{SetTransform{SvgIdRef{"box"}, scaled(2.0F, 2.0F)}}).ok());
    const Outcome scale_through_scale = planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 3.0F});
    CHECK(scale_through_scale.ok());
    {
        const Outcome child = planner.dispatch(Show{SvgIdRef{"box"}});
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
    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(planner.dispatch(Undo{}).ok());

    // A transformed nested container is the same boundary: the operation goes on the
    // container and the walk stops, rather than reaching its children twice.
    CHECK(planner.dispatch(Create{CreateGroup{"outer"}}).ok());
    CHECK(planner.dispatch(Create{CreateGroup{"inner", SvgIdRef{"outer"}}}).ok());
    CHECK(planner.dispatch(Create{CreateRect{"deep", units(0), units(0), units(4), units(4), std::nullopt,
                                            SvgIdRef{"inner"}}})
              .ok());
    CHECK(planner.dispatch(Set{SetTransform{SvgIdRef{"inner"}, scaled(2.0F, 2.0F)}}).ok());
    CHECK(planner.dispatch(Move{SvgIdRef{"outer"}, units(1), units(0)}).ok());
    {
        const Outcome deep = planner.dispatch(Show{SvgIdRef{"deep"}});
        if (std::holds_alternative<NodeView>(deep.view())) {
            const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(deep.view()).shape);
            CHECK(geometry.has_value());
            if (geometry) {
                CHECK(to_text(geometry->x) == "0");
                CHECK(to_text(geometry->w) == "4");
            }
        }
        const Outcome inner = planner.dispatch(Show{SvgIdRef{"inner"}});
        if (std::holds_alternative<NodeView>(inner.view())) {
            CHECK(transform_text(std::get<NodeView>(inner.view()).transform) == "translate(1 0) scale(2 2)");
        }
    }
    for (int edit = 0; edit < 5; ++edit) CHECK(planner.dispatch(Undo{}).ok());

    const Outcome explicit_leaf_cascade =
        planner.dispatch(Move{SvgIdRef{"box"}, units(1), units(1), EditTarget::Params, EditScope::Cascade});
    CHECK(explicit_leaf_cascade.ok());
    if (happened_with<event::Moved>(explicit_leaf_cascade)) {
        CHECK(std::get<event::Moved>(explicit_leaf_cascade.event()).mode == EditMode::Params);
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome default_leaf_move = planner.dispatch(Move{SvgIdRef{"box"}, units(1), units(1)});
    CHECK(default_leaf_move.ok());
    if (happened_with<event::Moved>(default_leaf_move)) {
        CHECK(std::get<event::Moved>(default_leaf_move.event()).mode == EditMode::Params);
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome restricted_group =
        planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(1), EditTarget::Params, EditScope::Restrict});
    CHECK(restricted_group.ok());
    if (happened_with<event::Moved>(restricted_group)) {
        CHECK(std::get<event::Moved>(restricted_group.event()).mode == EditMode::ContainerTransform);
    }
    {
        const Outcome layer = planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "translate(1 1)");
        }
        const Outcome box = planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(box.view())) {
            const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(box.view()).shape);
            CHECK(geometry.has_value());
            if (geometry) CHECK(to_text(geometry->x) == "0");
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome group_transform =
        planner.dispatch(Move{SvgIdRef{"layer"}, units(1), units(1), EditTarget::Transform});
    CHECK(group_transform.ok());
    if (happened_with<event::Moved>(group_transform)) {
        CHECK(std::get<event::Moved>(group_transform.event()).mode == EditMode::Transform);
    }
    {
        const Outcome layer = planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "translate(1 1)");
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());
    CHECK(refused_with<fault::TransformHasNoScope>(planner.dispatch(
        Move{SvgIdRef{"box"}, units(1), units(1), EditTarget::Transform, EditScope::Cascade})));

    // An empty container has no visible content to move, and changing its transform would
    // silently place whatever is inserted into it later. Both cascade and restrict refuse.
    CHECK(planner.dispatch(Create{CreateGroup{"empty-group"}}).ok());
    CHECK(refused_with<fault::EmptyContainer>(
        planner.dispatch(Move{SvgIdRef{"empty-group"}, units(1), units(0)})));
    CHECK(refused_with<fault::EmptyContainer>(planner.dispatch(
        Move{SvgIdRef{"empty-group"}, units(1), units(0), EditTarget::Params, EditScope::Restrict})));
    CHECK(refused_with<fault::EmptyContainer>(
        planner.dispatch(Move{SvgIdRef{"empty-group"}, units(1), units(0), EditTarget::Transform})));
    CHECK(refused_with<fault::EmptyContainer>(
        planner.dispatch(ScaleBy{SvgIdRef{"empty-group"}, 2.0F})));
    CHECK(planner.dispatch(Undo{}).ok());

    // Units: mm and cm are one system and convert, in the unit the value was written
    // in; inches are the other system and are not mixed into it.
    const Outcome ruler = planner.dispatch(Create{CreateRect{"ruler", Length{2.0F, Length::Unit::Cm},
                                                             Length{0.0F, Length::Unit::Mm},
                                                             Length{10.0F, Length::Unit::Mm},
                                                             Length{10.0F, Length::Unit::Mm}, std::nullopt}});
    CHECK(ruler.ok());
    CHECK(planner.dispatch(Move{SvgIdRef{"ruler"}, Length{5.0F, Length::Unit::Mm}, Length{0.0F, Length::Unit::Mm},
                                EditTarget::Params, EditScope::Restrict})
              .ok());  // 2cm + 5mm = 2.5cm
    const Outcome inch_into_metric =
        planner.dispatch(Move{SvgIdRef{"ruler"}, Length{1.0F, Length::Unit::In}, Length{0.0F, Length::Unit::Mm},
                              EditTarget::Params, EditScope::Restrict});
    CHECK(!inch_into_metric.ok());
    CHECK(refused_with<fault::IncompatibleLengths>(inch_into_metric));

    const Outcome converted = show_tree(planner, RootRef{});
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

    // A user unit is not a px: its size is whatever the viewport says, so that pair is
    // refused even though one of the two is a plain number.
    CHECK(planner.dispatch(Move{SvgIdRef{"box"}, units(5), units(0), EditTarget::Params, EditScope::Restrict}).ok());
    const Outcome px_into_user_unit =
        planner.dispatch(Move{SvgIdRef{"box"}, Length{1.0F, Length::Unit::Px}, units(0), EditTarget::Params,
                              EditScope::Restrict});
    CHECK(!px_into_user_unit.ok());
    CHECK(refused_with<fault::IncompatibleLengths>(px_into_user_unit));

    const Outcome relative = planner.dispatch(Create{CreateRect{"relative", Percentage{50.0F}, Percentage{0.0F},
                                                                units(1), units(1), std::nullopt}});
    CHECK(relative.ok());
    const Outcome into_percentage = planner.dispatch(
        Move{SvgIdRef{"relative"}, units(1), units(0), EditTarget::Params, EditScope::Restrict});
    CHECK(!into_percentage.ok());
    CHECK(refused_with<fault::IncompatibleLengths>(into_percentage));

    // --- the rest of the editing vocabulary ---

    const std::optional<Id> layer = document.find("layer");

    // A create says where the element goes, so a tree is built where it belongs
    // rather than moved there afterwards.
    const Outcome round = planner.dispatch(Create{CreateCircle{"c1", units(10), units(10), units(5),
                                                               Color{Color::RGB{0, 0, 255}}, SvgIdRef{"layer"}}});
    CHECK(round.ok());
    const std::optional<Id> dot = document.find("c1");
    CHECK(dot.has_value());
    if (dot && layer) CHECK(document.parent(*dot) == layer);

    // a text element and the character data inside it are two nodes, and one
    // instruction is still one transaction
    CHECK(planner.dispatch(Create{CreateText{"title", units(20), units(40), "hello world"}}).ok());
    const std::optional<Id> title = document.find("title");
    CHECK(title.has_value());
    if (title) {
        const std::vector<Id> inside = child_ids(document, *title);
        CHECK(inside.size() == 1);
        if (inside.size() == 1) {
            const std::optional<Node> content = document.node(inside.front());
            CHECK(content.has_value());
            if (content) {
                CHECK(std::holds_alternative<PlainText>(*content));
                if (std::holds_alternative<PlainText>(*content)) {
                    CHECK(std::get<PlainText>(*content).content == "hello world");
                }
            }
        }
    }

    // a line has no inside to fill, so the one colour it is given is a stroke
    CHECK(planner.dispatch(Create{CreateLine{"edge", units(0), units(0), units(10), units(10),
                                             Color{Color::RGB{255, 0, 0}}}})
              .ok());
    if (const std::optional<Id> edge = document.find("edge")) {
        const std::optional<Node> payload = document.node(*edge);
        CHECK(payload.has_value());
        if (payload) {
            const SVGNode& line_element = std::get<SVGNode>(*payload);
            CHECK(line_element.paint_attr.stroke.has_value());
            CHECK(!line_element.paint_attr.fill.has_value());
        }
    }

    // an ellipse is its own kind, and its radii are its own values
    CHECK(planner.dispatch(Create{CreateEllipse{"oval", units(0), units(0), units(30), units(10), std::nullopt}}).ok());
    CHECK(document.find("oval").has_value());

    // A container's default scale cascades into its descendants' params and leaves the
    // container's transform alone.
    const Outcome first_scale = planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 2.0F});
    CHECK(first_scale.ok());
    if (happened_with<event::Scaled>(first_scale)) {
        const event::Scaled& result = std::get<event::Scaled>(first_scale.event());
        CHECK(result.mode == EditMode::Cascade);
        CHECK(result.nodes >= 1);
    }
    const Outcome after_scale = show_tree(planner, RootRef{});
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
    CHECK(planner.dispatch(Undo{}).ok());
    {
        const Outcome back = show_tree(planner, RootRef{});
        const std::optional<ElementShape> plain_layer = node_in(back, "layer");
        CHECK(plain_layer.has_value());
        const std::optional<Transform> plain_layer_transform = transform_in(back, "layer");
        CHECK(plain_layer_transform && is_identity(*plain_layer_transform));
    }

    // A leaf's transform scale leaves its params where they are.
    const Outcome leaf_scale = planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F, EditTarget::Transform});
    CHECK(leaf_scale.ok());
    {
        const Outcome grown = planner.dispatch(Show{SvgIdRef{"box"}});
        if (std::holds_alternative<NodeView>(grown.view())) {
            const NodeShape& payload = std::get<NodeView>(grown.view()).shape;
            const std::optional<Shape::Rect> geometry = rect_of(payload);
            CHECK(geometry.has_value());
            if (geometry) CHECK(to_text(geometry->w) == "10");
            const NodeView& node_view = std::get<NodeView>(grown.view());
            CHECK(transform_text(node_view.transform) == "scale(2 2)");
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());

    const Outcome explicit_leaf_scale =
        planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F, EditTarget::Params, EditScope::Cascade});
    CHECK(explicit_leaf_scale.ok());
    if (happened_with<event::Scaled>(explicit_leaf_scale)) {
        CHECK(std::get<event::Scaled>(explicit_leaf_scale.event()).mode == EditMode::Params);
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome default_leaf_scale = planner.dispatch(ScaleBy{SvgIdRef{"box"}, 2.0F});
    CHECK(default_leaf_scale.ok());
    if (happened_with<event::Scaled>(default_leaf_scale)) {
        CHECK(std::get<event::Scaled>(default_leaf_scale.event()).mode == EditMode::Params);
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome restricted_scale =
        planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 2.0F, EditTarget::Params, EditScope::Restrict});
    CHECK(restricted_scale.ok());
    if (happened_with<event::Scaled>(restricted_scale)) {
        CHECK(std::get<event::Scaled>(restricted_scale.event()).mode == EditMode::ContainerTransform);
    }
    {
        const Outcome layer = planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "scale(2 2)");
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome group_transform_scale =
        planner.dispatch(ScaleBy{SvgIdRef{"layer"}, 2.0F, EditTarget::Transform});
    CHECK(group_transform_scale.ok());
    if (happened_with<event::Scaled>(group_transform_scale)) {
        CHECK(std::get<event::Scaled>(group_transform_scale.event()).mode == EditMode::Transform);
    }
    {
        const Outcome layer = planner.dispatch(Show{SvgIdRef{"layer"}});
        if (std::holds_alternative<NodeView>(layer.view())) {
            CHECK(transform_text(std::get<NodeView>(layer.view()).transform) == "scale(2 2)");
        }
    }
    CHECK(planner.dispatch(Undo{}).ok());

    // A scale of a shape is its own values, and the whole instruction is one undo
    if (dot) {
        CHECK(planner.dispatch(Set{SetStrokeWidth{SvgIdRef{"c1"}, units(2)}}).ok());
        CHECK(planner.dispatch(ScaleBy{SvgIdRef{"c1"}, 3.0F, EditTarget::Params, EditScope::Restrict}).ok());
        const Outcome after_growth = show_tree(planner, RootRef{});
        const std::optional<ElementShape> grown_dot = node_in(after_growth, "c1");
        CHECK(grown_dot.has_value());
        if (grown_dot) {
            const Shape& shape = std::get<Shape>(grown_dot->data);
            CHECK(std::holds_alternative<Shape::Circle>(shape.specific));
            if (std::holds_alternative<Shape::Circle>(shape.specific)) {
                const Shape::Circle& geometry = std::get<Shape::Circle>(shape.specific);
                CHECK(to_text(geometry.r) == "15");
                CHECK(to_text(geometry.cx) == "30");
            }
            const std::optional<LengthPercentage> stroke_width =
                present_length_percentage(grown_dot->paint_attr.stroke_width);
            CHECK(stroke_width.has_value());
            if (stroke_width) {
                CHECK(to_text(*stroke_width) == "6");
            }
        }
        CHECK(planner.dispatch(Undo{}).ok());
        CHECK(planner.dispatch(Undo{}).ok());
    }

    // A group takes the place of the first node it takes - standing where that node
    // stood, before the first sibling after it that is not taken itself - and
    // holds the rest in the order the command wrote them.
    const std::optional<Id> box_node = document.find("box");
    const std::optional<Id> ruler_node = document.find("ruler");
    CHECK(box_node.has_value());
    CHECK(ruler_node.has_value());
    // Keep the group below the root: a root-level group is deliberately not ungroupable.
    if (layer) CHECK(planner.dispatch(AddTo{SvgIdRef{"layer"}, SvgIdRef{"box"}}).ok());
    std::optional<Id> level;  // the tree the two of them stand in
    if (box_node) level = document.parent(*box_node);
    CHECK(level.has_value());
    if (box_node && ruler_node && level) {
        const std::vector<Id> before = child_ids(document, *level);
        CHECK(planner.dispatch(Group{"pair", {SvgIdRef{"box"}, SvgIdRef{"ruler"}}}).ok());
        const std::optional<Id> pair = document.find("pair");
        CHECK(pair.has_value());
        if (pair) {
            CHECK(document.parent(*pair) == level);
            CHECK(child_ids(document, *pair) ==
                  std::vector<Id>({*box_node, *ruler_node}));
            CHECK(document.parent(*box_node) == pair);
            CHECK(document.parent(*ruler_node) == pair);

            // the group stands in the place the first node had, and the nodes that
            // were not taken keep their order around it
            std::vector<Id> with_group;
            for (const Id sibling : before) {
                if (sibling == *box_node) {
                    with_group.push_back(*pair);
                    continue;
                }
                if (sibling == *ruler_node) continue;
                with_group.push_back(sibling);
            }
            CHECK(child_ids(document, *level) == with_group);

            // ungroup gives the members back the group's place, keeping their own
            // order, and the node that stood after the group still stands after them
            CHECK(planner.dispatch(Ungroup{SvgIdRef{"pair"}}).ok());
            CHECK(document.find("pair") == std::nullopt);
            std::vector<Id> released;
            for (const Id sibling : with_group) {
                if (sibling == *pair) {
                    released.push_back(*box_node);
                    released.push_back(*ruler_node);
                    continue;
                }
                released.push_back(sibling);
            }
            CHECK(child_ids(document, *level) == released);
        }
    }

    // SVG paints later children on top, so the last child is the front.
    if (box_node && level) {
        CHECK(happened_with<event::MovedToFront>(planner.dispatch(Front{SvgIdRef{"box"}})));
        CHECK(child_ids(document, *level).back() == *box_node);
        CHECK(happened_with<event::AlreadyFront>(planner.dispatch(Front{SvgIdRef{"box"}})));
        CHECK(happened_with<event::MovedToBack>(planner.dispatch(Back{SvgIdRef{"box"}})));
        CHECK(child_ids(document, *level).front() == *box_node);
        CHECK(happened_with<event::AlreadyBack>(planner.dispatch(Back{SvgIdRef{"box"}})));
    }
    const Outcome rootless_order = planner.dispatch(Back{RootRef{}});
    CHECK(!rootless_order.ok());
    CHECK(refused_with<fault::RootHasNoSiblings>(rootless_order));

    // A group of nothing, and a name that is taken, are both refused
    CHECK(!planner.dispatch(Group{"empty", {}}).ok());
    CHECK(!planner.dispatch(Group{"box", {SvgIdRef{"box"}}}).ok());
    CHECK(!planner.dispatch(Create{CreateCircle{"box", units(0), units(0), units(1), std::nullopt}}).ok());

    // --- setting one attribute ---

    // A set is one named field and one transaction: the node keeps its place and its
    // children, and the whole edit goes back with one undo.
    const std::size_t set_depth = document.depth();
    CHECK(planner.dispatch(Set{SetX{SvgIdRef{"box"}, units(7)}}).ok());
    CHECK(document.depth() == set_depth + 1);
    const Outcome after_set_x = planner.dispatch(Show{SvgIdRef{"box"}});
    CHECK(std::holds_alternative<NodeView>(after_set_x.view()));
    if (std::holds_alternative<NodeView>(after_set_x.view())) {
        const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(after_set_x.view()).shape);
        CHECK(geometry.has_value());
        if (geometry) CHECK(to_text(geometry->x) == "7");
    }
    CHECK(planner.dispatch(Undo{}).ok());
    const Outcome after_undo_set = planner.dispatch(Show{SvgIdRef{"box"}});
    if (std::holds_alternative<NodeView>(after_undo_set.view())) {
        const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(after_undo_set.view()).shape);
        if (geometry) CHECK(to_text(geometry->x) != "7");
    }
    CHECK(planner.dispatch(Redo{}).ok());

    const Outcome negative_w =
        planner.dispatch(Set{SetW{SvgIdRef{"box"}, Length{-1.0F, Length::Unit::UserUnit}}});
    CHECK(!negative_w.ok());
    CHECK(refused_with<fault::NegativeDimension>(negative_w));
    const Outcome zero_root_width = planner.dispatch(Set{SetWidth{RootRef{}, Length{0.0F, Length::Unit::UserUnit}}});
    CHECK(!zero_root_width.ok());
    CHECK(refused_with<fault::NonPositiveCanvas>(zero_root_width));
    const Outcome unknown_w = planner.dispatch(Set{SetW{SvgIdRef{"layer"}, Length{-1.0F, Length::Unit::UserUnit}}});
    CHECK(!unknown_w.ok());
    CHECK(refused_with<fault::UnknownAttribute>(unknown_w));

    // paint, class and stroke width are fields of the element itself
    CHECK(planner.dispatch(Set{SetFill{SvgIdRef{"box"}, Paint{Color{Color::RGB{0, 255, 0}}}}}).ok());
    CHECK(planner.dispatch(Set{SetClass{SvgIdRef{"box"}, "highlight"}}).ok());
    CHECK(planner.dispatch(Set{SetStrokeWidth{SvgIdRef{"box"}, units(2)}}).ok());
    const Outcome painted = planner.dispatch(Show{SvgIdRef{"box"}});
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

    // the transform is one attribute, and `none` clears it
    CHECK(planner.dispatch(Set{SetTransform{SvgIdRef{"layer"}, translated(units(5), units(6))}}).ok());
    const Outcome transformed = planner.dispatch(Show{SvgIdRef{"layer"}});
    if (std::holds_alternative<NodeView>(transformed.view())) {
        const NodeView& node_view = std::get<NodeView>(transformed.view());
        CHECK(transform_text(node_view.transform) == "translate(5 6)");
        CHECK(to_text(node_view.transform.e) == "5");
        CHECK(to_text(node_view.transform.f) == "6");
    }
    CHECK(planner.dispatch(Set{SetTransform{SvgIdRef{"layer"}, Transform{}}}).ok());
    const Outcome cleared = planner.dispatch(Show{SvgIdRef{"layer"}});
    if (std::holds_alternative<NodeView>(cleared.view())) {
        CHECK(is_identity(std::get<NodeView>(cleared.view()).transform));
    }

    // `width` is the root element's canvas; `w` is a rect's side, and neither node has
    // the other's attribute
    CHECK(planner.dispatch(Set{SetWidth{RootRef{}, units(1024)}}).ok());
    if (const std::optional<Node> root_payload = document.node(document.root())) {
        const Container& container = std::get<Container>(std::get<SVGNode>(*root_payload).data);
        CHECK(std::holds_alternative<Container::SVG>(container.specific));
        if (std::holds_alternative<Container::SVG>(container.specific)) {
            const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
            const std::optional<LengthPercentage> width = present_length_percentage(canvas.width);
            CHECK(width.has_value());
            if (width) CHECK(to_text(*width) == "1024");
        }
    }
    // `width` is the SVG spelling of a rect's side too; `w` is the short form
    CHECK(planner.dispatch(Set{SetWidth{SvgIdRef{"box"}, units(11)}}).ok());
    const Outcome widened_rect = planner.dispatch(Show{SvgIdRef{"box"}});
    if (std::holds_alternative<NodeView>(widened_rect.view())) {
        const std::optional<Shape::Rect> geometry = rect_of(std::get<NodeView>(widened_rect.view()).shape);
        if (geometry) CHECK(to_text(geometry->w) == "11");
    }

    const Outcome unknown_on_circle = planner.dispatch(Set{SetX{SvgIdRef{"c1"}, units(1)}});
    CHECK(!unknown_on_circle.ok());
    CHECK(refused_with<fault::UnknownAttribute>(unknown_on_circle));
    if (refused_with<fault::UnknownAttribute>(unknown_on_circle)) {
        CHECK(std::get<fault::UnknownAttribute>(unknown_on_circle.refusal()).name == "x");
    }
    const Outcome unknown_on_rect = planner.dispatch(Set{SetCx{SvgIdRef{"box"}, units(1)}});
    CHECK(!unknown_on_rect.ok());
    CHECK(refused_with<fault::UnknownAttribute>(unknown_on_rect));
    if (refused_with<fault::UnknownAttribute>(unknown_on_rect)) {
        CHECK(std::get<fault::UnknownAttribute>(unknown_on_rect.refusal()).name == "cx");
    }
    CHECK(!planner.dispatch(Set{SetFill{SvgIdRef{"nothing"}, Paint{Color{Color::None{}}}}}).ok());

    // A text's content is character data in a child, and `text` updates the element's words
    // whether it is named by the element or by the child's own handle.
    CHECK(planner.dispatch(Set{SetText{SvgIdRef{"title"}, "hello again"}}).ok());
    const Outcome reworded = planner.dispatch(Show{SvgIdRef{"title"}});
    CHECK(std::holds_alternative<NodeView>(reworded.view()));
    if (std::holds_alternative<NodeView>(reworded.view())) {
        CHECK(std::get<NodeView>(reworded.view()).text == "hello again");
    }
    if (title) {
        const std::vector<Id> inside = child_ids(document, *title);
        CHECK(inside.size() == 1);
        if (inside.size() == 1) {
            CHECK(planner.dispatch(Set{SetText{HandleRef{inside.front()}, "direct words"}}).ok());
            const Outcome direct = planner.dispatch(Show{SvgIdRef{"title"}});
            if (std::holds_alternative<NodeView>(direct.view())) {
                CHECK(std::get<NodeView>(direct.view()).text == "direct words");
            }
        }
    }
    const Outcome text_on_rect = planner.dispatch(Set{SetText{SvgIdRef{"box"}, "not a text"}});
    CHECK(!text_on_rect.ok());
    CHECK(refused_with<fault::UnknownAttribute>(text_on_rect));
    if (refused_with<fault::UnknownAttribute>(text_on_rect)) {
        CHECK(std::get<fault::UnknownAttribute>(text_on_rect.refusal()).name == "text");
    }
    CHECK(planner.dispatch(Set{SetContent{SvgIdRef{"title"}, "legacy alias"}}).ok());

    // A container cannot be moved under a group that would already be inside it.
    CHECK(planner.dispatch(Create{CreateGroup{"inner", SvgIdRef{"layer"}}}).ok());
    const Outcome add_cycle = planner.dispatch(AddTo{SvgIdRef{"inner"}, SvgIdRef{"layer"}});
    CHECK(!add_cycle.ok());
    CHECK(refused_with<fault::CannotAddToOwnDescendant>(add_cycle));
    const Outcome group_cycle = planner.dispatch(Group{"cycle", {SvgIdRef{"inner"}, SvgIdRef{"layer"}}});
    CHECK(!group_cycle.ok());
    CHECK(refused_with<fault::CannotGroupIntoOwnDescendant>(group_cycle));
    const Outcome group_duplicate = planner.dispatch(Group{"again", {SvgIdRef{"box"}, SvgIdRef{"box"}}});
    CHECK(!group_duplicate.ok());
    CHECK(refused_with<fault::DuplicateGroupMember>(group_duplicate));

    // The canvas is the root element's own size, and setting it is a checkpoint: the
    // frame behind the drawing is what the document is now, so nothing before it can
    // be undone.
    const Outcome before_canvas = planner.dispatch(ShowHistory{});
    CHECK(before_canvas.ok());
    CHECK(planner.dispatch(
              SetCanvas{maybe_length_percentage(Length{1024.0F, Length::Unit::UserUnit}), Unset{}})
              .ok());
    CHECK(document.depth() == 0);
    CHECK(!document.can_undo());
    CHECK(document.undo_barred_by_io());
    if (std::holds_alternative<HistoryView>(before_canvas.view())) {
        const HistoryView& history = std::get<HistoryView>(before_canvas.view());
        CHECK(history.cursor.get().depth == 0);
        CHECK(history.entries.get().empty());
    }
    const std::optional<Node> root_payload = document.node(document.root());
    CHECK(root_payload.has_value());
    if (root_payload && std::holds_alternative<SVGNode>(*root_payload)) {
        const Container& container = std::get<Container>(std::get<SVGNode>(*root_payload).data);
        CHECK(std::holds_alternative<Container::SVG>(container.specific));
        if (std::holds_alternative<Container::SVG>(container.specific)) {
            const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
            const std::optional<LengthPercentage> width = present_length_percentage(canvas.width);
            const std::optional<LengthPercentage> height = present_length_percentage(canvas.height);
            CHECK(width.has_value() && height.has_value());
            if (width) CHECK(to_text(*width) == "1024");
            if (height) CHECK(to_text(*height) == "600");
        }
    }

    // `save` writes where the document was read from unless it is given a path of its
    // own, and a document that came from nowhere has no such path.
    const Outcome nowhere = planner.dispatch(Save{std::nullopt});
    CHECK(!nowhere.ok());
    CHECK(nowhere.kind == Kind::Context);
    CHECK(refused_with<fault::MissingSourcePath>(nowhere));
    CHECK(document.depth() == 0);  // and a save that failed is not a checkpoint

    const std::filesystem::path save_directory = std::filesystem::temp_directory_path() / "svg_editor_pipeline";
    std::filesystem::create_directories(save_directory);
    const std::string save_path = (save_directory / "pipeline_out.svg").string();
    CHECK(planner.dispatch(Create{CreateGroup{"saved-layer"}}).ok());
    const Outcome before_save = planner.dispatch(ShowHistory{});
    CHECK(before_save.ok());
    CHECK(document.depth() == 1);
    const Outcome saved = planner.dispatch(Save{save_path});
    CHECK(saved.ok());
    CHECK(happened_with<event::Saved>(saved));
    if (happened_with<event::Saved>(saved)) {
        CHECK(std::get<event::Saved>(saved.event()).elements == document.element_count());
    }
    if (std::holds_alternative<HistoryView>(before_save.view())) {
        const HistoryView& history = std::get<HistoryView>(before_save.view());
        CHECK(history.cursor.get().depth == 0);
        CHECK(history.entries.get().empty());
    }
    const Outcome undo_at_save = planner.dispatch(Undo{});
    CHECK(!undo_at_save.ok());
    CHECK(refused_with<fault::UndoAfterIo>(undo_at_save));

    // `init` replaces the document instead of editing it: the tree, the history, the
    // file behind it and the canvas all start over, and the canvas it names is what
    // the new root carries.
    const Outcome fresh = planner.dispatch(
        Init{maybe_length_percentage(Length{400.0F, Length::Unit::UserUnit}), Unset{}});
    CHECK(fresh.ok());
    CHECK(fresh.kind == Kind::Context);
    CHECK(child_ids(document, document.root()).empty());
    CHECK(document.find("box") == std::nullopt);
    CHECK(document.depth() == 0);
    CHECK(!document.can_undo());
    CHECK(document.undo_barred_by_io());
    if (const std::optional<Node> payload = document.node(document.root())) {
        const Container& container = std::get<Container>(std::get<SVGNode>(*payload).data);
        const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
        const std::optional<LengthPercentage> width = present_length_percentage(canvas.width);
        const std::optional<LengthPercentage> height = present_length_percentage(canvas.height);
        CHECK(width.has_value() && height.has_value());
        if (width) CHECK(to_text(*width) == "400");
        if (height) CHECK(to_text(*height) == "600");  // the side left out
    }

    // A group directly under <svg> is a top-level container; it cannot be ungrouped
    // into the root. A childless group below that level is still a valid group, and
    // ungrouping it removes it without pretending it was a composite shape.
    CHECK(planner.dispatch(Create{CreateGroup{"scene"}}).ok());
    CHECK(planner.dispatch(Create{CreateRect{"inside", units(0), units(0), units(1), units(1), std::nullopt,
                                            SvgIdRef{"scene"}, true}})
              .ok());
    const std::optional<Id> scene = document.find("scene");
    const std::optional<Id> inside = document.find("inside");
    CHECK(scene.has_value());
    CHECK(inside.has_value());
    const Outcome top_child = planner.dispatch(Ungroup{SvgIdRef{"scene"}});
    CHECK(!top_child.ok());
    CHECK(refused_with<fault::CannotUngroupTopLevelContainer>(top_child));
    if (scene && inside) {
        CHECK(document.parent(*inside) == scene);
    }

    CHECK(planner.dispatch(Create{CreateGroup{"outer"}}).ok());
    CHECK(planner.dispatch(Create{CreateGroup{"empty", SvgIdRef{"outer"}}}).ok());
    const Outcome empty_ungroup = planner.dispatch(Ungroup{SvgIdRef{"empty"}});
    CHECK(empty_ungroup.ok());
    CHECK(document.find("empty") == std::nullopt);
    CHECK(document.find("outer").has_value());

    // A typed instruction cannot smuggle a non-finite value past the front-end parser:
    // the Editor refuses it too. A finite value may still overflow when scaled, and a
    // refused scale leaves the node exactly as it was.
    const Outcome nan_rect =
        planner.dispatch(Create{CreateRect{"nan-rect", Length{std::numeric_limits<float>::quiet_NaN(),
                                                              Length::Unit::UserUnit},
                                           units(0), units(1), units(1), std::nullopt}});
    CHECK(!nan_rect.ok());
    CHECK(refused_with<fault::NonFiniteValue>(nan_rect));

    const Outcome huge = planner.dispatch(
        Create{CreateRect{"huge", units(3.0e38F), units(0), units(3.0e38F), units(1), std::nullopt}});
    CHECK(huge.ok());
    const Outcome overflow =
        planner.dispatch(ScaleBy{SvgIdRef{"huge"}, 2.0F, EditTarget::Params, EditScope::Restrict});
    CHECK(!overflow.ok());
    CHECK(refused_with<fault::NonFiniteValue>(overflow));
    if (const std::optional<Id> huge_id = document.find("huge")) {
        if (const std::optional<Node> payload = document.node(*huge_id)) {
            const std::optional<Shape::Rect> geometry = rect_of(*payload);
            CHECK(geometry.has_value());
            if (geometry) CHECK(numeric_value(geometry->w) == 3.0e38F);
        }
    }

    // A transformed node is a coordinate-system boundary itself. Moving a group turned 90
    // degrees by (10,0) has to be a parent-space move, so it belongs in front of the
    // rotation; writing x += 10 under the rotation would move it down instead.
    {
        Document turned_document;
        Editor turned_editor{turned_document};
        FileSystem turned_file_system{turned_document};
        Planner turned_planner{turned_document, turned_editor, turned_file_system};
        CHECK(turned_planner.dispatch(Init{}).ok());
        CHECK(turned_planner.dispatch(Create{CreateGroup{"turned"}}).ok());
        CHECK(turned_planner.dispatch(Create{CreateRect{"under-turned", units(0), units(0), units(10), units(10),
                                                        std::nullopt, SvgIdRef{"turned"}}})
                  .ok());
        CHECK(turned_planner.dispatch(Set{SetTransform{SvgIdRef{"turned"}, rotated(90.0F)}}).ok());

        const Outcome default_move = turned_planner.dispatch(Move{SvgIdRef{"turned"}, units(10), units(0)});
        CHECK(default_move.ok());
        if (happened_with<event::Moved>(default_move)) {
            const event::Moved& moved = std::get<event::Moved>(default_move.event());
            CHECK(moved.mode == EditMode::Transform);
            CHECK(moved.nodes == 1);
        }
        const Outcome after_default = show_tree(turned_planner, RootRef{});
        const std::optional<Transform> turned_transform = transform_in(after_default, "turned");
        CHECK(turned_transform.has_value());
        if (turned_transform) {
            CHECK(transform_text(*turned_transform) == "translate(10 0) rotate(90)");
        }
        const std::optional<ElementShape> child = node_in(after_default, "under-turned");
        CHECK(child.has_value());
        if (child) {
            const std::optional<Shape::Rect> geometry = rect_of(*child);
            CHECK(geometry.has_value());
            if (geometry) {
                CHECK(to_text(geometry->x) == "0");
                CHECK(to_text(geometry->y) == "0");
            }
        }
        CHECK(turned_planner.dispatch(Undo{}).ok());

        // Saying `params` does not make local params mean parent space: the transformed
        // node still takes the edit in its transform.
        const Outcome params_move = turned_planner.dispatch(
            Move{SvgIdRef{"turned"}, units(10), units(0), EditTarget::Params, EditScope::Cascade});
        CHECK(params_move.ok());
        if (happened_with<event::Moved>(params_move)) {
            CHECK(std::get<event::Moved>(params_move.event()).mode == EditMode::Transform);
        }
        const Outcome after_params = turned_planner.dispatch(Show{SvgIdRef{"turned"}});
        if (std::holds_alternative<NodeView>(after_params.view())) {
            CHECK(transform_text(std::get<NodeView>(after_params.view()).transform) == "translate(10 0) rotate(90)");
        }
        CHECK(turned_planner.dispatch(Undo{}).ok());

        // A leaf with its own transform is the same boundary, and scale takes the same
        // route so a rotated leaf grows around its own origin in the parent's space.
        CHECK(turned_planner.dispatch(Create{CreateRect{"turned-leaf", units(0), units(0), units(10), units(10),
                                                        std::nullopt}})
                  .ok());
        CHECK(turned_planner.dispatch(Set{SetTransform{SvgIdRef{"turned-leaf"}, rotated(90.0F)}}).ok());
        const Outcome leaf_move = turned_planner.dispatch(
            Move{SvgIdRef{"turned-leaf"}, units(10), units(0), EditTarget::Params, EditScope::Restrict});
        CHECK(leaf_move.ok());
        if (happened_with<event::Moved>(leaf_move)) {
            CHECK(std::get<event::Moved>(leaf_move.event()).mode == EditMode::Transform);
        }
        const Outcome leaf_view = turned_planner.dispatch(Show{SvgIdRef{"turned-leaf"}});
        if (std::holds_alternative<NodeView>(leaf_view.view())) {
            const NodeView& view = std::get<NodeView>(leaf_view.view());
            const std::optional<Shape::Rect> geometry = rect_of(view.shape);
            CHECK(geometry.has_value());
            if (geometry) {
                CHECK(to_text(geometry->x) == "0");
                CHECK(to_text(geometry->y) == "0");
            }
            CHECK(transform_text(view.transform) == "translate(10 0) rotate(90)");
        }
        CHECK(turned_planner.dispatch(Undo{}).ok());
        const Outcome leaf_scale =
            turned_planner.dispatch(ScaleBy{SvgIdRef{"turned-leaf"}, 2.0F, EditTarget::Params, EditScope::Restrict});
        CHECK(leaf_scale.ok());
        if (happened_with<event::Scaled>(leaf_scale)) {
            CHECK(std::get<event::Scaled>(leaf_scale.event()).mode == EditMode::Transform);
        }
        const Outcome after_leaf_scale = turned_planner.dispatch(Show{SvgIdRef{"turned-leaf"}});
        if (std::holds_alternative<NodeView>(after_leaf_scale.view())) {
            CHECK(transform_text(std::get<NodeView>(after_leaf_scale.view()).transform) == "rotate(90) scale(2 2)");
        }
    }

    // The Editor files each committed edit's structured event under its hive commit id.
    // Undo and redo expose the event of the commit they cross, in either direction, and
    // a new branch after undo replaces the redo tail's metadata with its own.
    {
        Document replay_document;
        Editor replay_editor(replay_document);
        FileSystem replay_file_system(replay_document);
        Planner replay_planner(replay_document, replay_editor, replay_file_system);
        CHECK(replay_planner.dispatch(Init{}).ok());
        const CommitId baseline = replay_document.commit_id();
        CHECK(baseline != 0);
        CHECK(replay_planner.dispatch(Create{CreateRect{"r", units(0), units(0), units(1), units(1), std::nullopt}})
                  .ok());
        const CommitId created_commit = replay_document.commit_id();
        CHECK(replay_planner.dispatch(Move{SvgIdRef{"r"}, units(5), units(7)}).ok());
        const CommitId moved_commit = replay_document.commit_id();
        CHECK(replay_planner.dispatch(Set{SetClass{SvgIdRef{"r"}, "moved"}}).ok());
        const CommitId class_commit = replay_document.commit_id();
        CHECK(baseline < created_commit);
        CHECK(created_commit < moved_commit);
        CHECK(moved_commit < class_commit);

        const Outcome undo_class = replay_planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(undo_class));
        if (happened_with<event::Undone>(undo_class)) {
            CHECK(std::get<event::Undone>(undo_class.event()).checkout == moved_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Undone>(undo_class.event()).original;
            CHECK(original.has_value());
            if (original) {
                CHECK(std::holds_alternative<event::AttributeSet>(*original));
                if (std::holds_alternative<event::AttributeSet>(*original)) {
                    CHECK(std::get<event::AttributeSet>(*original).attribute == "class");
                    CHECK(std::get<event::AttributeSet>(*original).value == "moved");
                }
            }
        }

        const Outcome undo_move = replay_planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(undo_move));
        if (happened_with<event::Undone>(undo_move)) {
            CHECK(std::get<event::Undone>(undo_move.event()).checkout == created_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Undone>(undo_move.event()).original;
            CHECK(original.has_value());
            if (original) {
                CHECK(std::holds_alternative<event::Moved>(*original));
                if (std::holds_alternative<event::Moved>(*original)) {
                    const event::Moved& moved = std::get<event::Moved>(*original);
                    CHECK(to_text(moved.dx) == "5");
                    CHECK(to_text(moved.dy) == "7");
                }
            }
        }

        const Outcome redo_move = replay_planner.dispatch(Redo{});
        CHECK(happened_with<event::Redone>(redo_move));
        if (happened_with<event::Redone>(redo_move)) {
            CHECK(std::get<event::Redone>(redo_move.event()).checkout == moved_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Redone>(redo_move.event()).original;
            CHECK(original.has_value());
            if (original) CHECK(std::holds_alternative<event::Moved>(*original));
        }

        const Outcome redo_class = replay_planner.dispatch(Redo{});
        CHECK(happened_with<event::Redone>(redo_class));
        if (happened_with<event::Redone>(redo_class)) {
            CHECK(std::get<event::Redone>(redo_class.event()).checkout == class_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Redone>(redo_class.event()).original;
            CHECK(original.has_value());
            if (original) CHECK(std::holds_alternative<event::AttributeSet>(*original));
        }

        const Outcome listed = replay_planner.dispatch(ShowHistory{});
        CHECK(listed.ok());
        CHECK(std::holds_alternative<HistoryView>(listed.view()));
        if (std::holds_alternative<HistoryView>(listed.view())) {
            const HistoryView& history = std::get<HistoryView>(listed.view());
            const event::HistoryCursor& cursor = history.cursor.get();
            const event::HistoryEntries& entries = history.entries.get();
            CHECK(cursor.baseline == baseline);
            CHECK(cursor.head == class_commit);
            CHECK(cursor.position == 3);
            CHECK(cursor.depth == 3);
            CHECK(entries.size() == 3);
            if (entries.size() == 3) {
                CHECK(entries[0].commit == created_commit);
                CHECK(entries[0].position == 1);
                CHECK(entries[1].commit == moved_commit);
                CHECK(entries[1].position == 2);
                CHECK(entries[2].commit == class_commit);
                CHECK(entries[2].position == 3);
                CHECK(std::holds_alternative<event::AttributeSet>(entries[2].outcome));
            }
        }

        const Outcome recent = replay_planner.dispatch(ShowHistory{std::size_t{1}});
        CHECK(recent.ok());
        if (std::holds_alternative<HistoryView>(recent.view())) {
            const HistoryView& history = std::get<HistoryView>(recent.view());
            const event::HistoryEntries& entries = history.entries.get();
            CHECK(history.limit == 1);
            CHECK(entries.size() == 3);
            if (entries.size() == 3) {
                CHECK(entries[0].commit == created_commit);
                CHECK(entries[1].commit == moved_commit);
                CHECK(entries[2].commit == class_commit);
            }
        }

        const Outcome jumped = replay_planner.dispatch(Checkout{moved_commit});
        CHECK(happened_with<event::CheckedOut>(jumped));
        if (happened_with<event::CheckedOut>(jumped)) {
            const event::CheckedOut& checkout = std::get<event::CheckedOut>(jumped.event());
            CHECK(checkout.commit == moved_commit);
            CHECK(checkout.position == 2);
            CHECK(checkout.baseline == baseline);
            CHECK(checkout.timeline.entries.get().size() == 3);
            CHECK(!checkout.no_effect);
        }
        CHECK(replay_document.commit_id() == moved_commit);
        CHECK(replay_document.position() == 2);
        CHECK(replay_document.can_redo());

        // A cap of two keeps one neighboring commit on each side of HEAD.
        const Outcome centered = replay_planner.dispatch(ShowHistory{std::size_t{2}});
        CHECK(centered.ok());
        if (std::holds_alternative<HistoryView>(centered.view())) {
            const HistoryView& history = std::get<HistoryView>(centered.view());
            const event::HistoryCursor& cursor = history.cursor.get();
            const event::HistoryEntries& entries = history.entries.get();
            CHECK(cursor.baseline == baseline);
            CHECK(cursor.head == moved_commit);
            CHECK(entries.size() == 3);
            if (entries.size() == 3) {
                CHECK(entries[0].position == 1);
                CHECK(entries[1].position == 2);
                CHECK(entries[2].position == 3);
            }
        }

        // A cap too small to include all anchors still returns HEAD, the baseline, and
        // the newest edit; the renderer fills the folded ranges between them.
        const Outcome anchored = replay_planner.dispatch(ShowHistory{std::size_t{1}});
        CHECK(anchored.ok());
        if (std::holds_alternative<HistoryView>(anchored.view())) {
            const HistoryView& history = std::get<HistoryView>(anchored.view());
            const event::HistoryEntries& entries = history.entries.get();
            CHECK(entries.size() == 3);
            if (entries.size() == 3) {
                CHECK(entries[0].position == 1);
                CHECK(entries[1].position == 2);
                CHECK(entries[2].position == 3);
            }
        }

        const Outcome returned = replay_planner.dispatch(Checkout{class_commit});
        CHECK(happened_with<event::CheckedOut>(returned));
        CHECK(replay_document.commit_id() == class_commit);
        CHECK(replay_document.position() == 3);

        const Outcome same_head = replay_planner.dispatch(Checkout{class_commit});
        CHECK(happened_with<event::CheckedOut>(same_head));
        if (happened_with<event::CheckedOut>(same_head)) {
            const event::CheckedOut& checkout = std::get<event::CheckedOut>(same_head.event());
            CHECK(checkout.position == 3);
            CHECK(checkout.no_effect);
            CHECK(checkout.touched.empty());
            CHECK(checkout.timeline.entries.get().size() == 3);
        }

        // The baseline is not an edit, so it is absent from the entry list, but the view
        // exposes its id and checkout can return to it.
        const Outcome at_baseline = replay_planner.dispatch(Checkout{baseline});
        CHECK(happened_with<event::CheckedOut>(at_baseline));
        if (happened_with<event::CheckedOut>(at_baseline)) {
            const event::CheckedOut& checkout = std::get<event::CheckedOut>(at_baseline.event());
            CHECK(checkout.commit == baseline);
            CHECK(checkout.position == 0);
            CHECK(!checkout.no_effect);
            CHECK(checkout.timeline.entries.get().size() == 3);
        }
        CHECK(replay_document.commit_id() == baseline);
        CHECK(replay_document.position() == 0);
        CHECK(replay_planner.dispatch(Checkout{class_commit}).ok());

        CHECK(replay_planner.dispatch(Undo{}).ok());
        CHECK(replay_planner.dispatch(Create{CreateCircle{"c", units(1), units(1), units(1), std::nullopt}}).ok());
        const CommitId branch_commit = replay_document.commit_id();
        CHECK(branch_commit > class_commit);
        CHECK(replay_document.commit_at(2) == branch_commit);
        const Outcome undo_branch = replay_planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(undo_branch));
        if (happened_with<event::Undone>(undo_branch)) {
            CHECK(std::get<event::Undone>(undo_branch.event()).checkout == moved_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Undone>(undo_branch.event()).original;
            CHECK(original.has_value());
            if (original) CHECK(std::holds_alternative<event::Created>(*original));
        }

        const Outcome redo_branch = replay_planner.dispatch(Redo{});
        CHECK(happened_with<event::Redone>(redo_branch));
        if (happened_with<event::Redone>(redo_branch)) {
            CHECK(std::get<event::Redone>(redo_branch.event()).checkout == branch_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Redone>(redo_branch.event()).original;
            CHECK(original.has_value());
            if (original) CHECK(std::holds_alternative<event::Created>(*original));
        }

        // The commit before the branch kept its own outcome while the tail was replaced.
        CHECK(replay_planner.dispatch(Undo{}).ok());
        const Outcome undo_after_branch = replay_planner.dispatch(Undo{});
        CHECK(happened_with<event::Undone>(undo_after_branch));
        if (happened_with<event::Undone>(undo_after_branch)) {
            CHECK(std::get<event::Undone>(undo_after_branch.event()).checkout == created_commit);
            const std::optional<event::EditEvent> original =
                std::get<event::Undone>(undo_after_branch.event()).original;
            CHECK(original.has_value());
            if (original) CHECK(std::holds_alternative<event::Moved>(*original));
        }

        // Views already returned by `history` and `checkout` refer to the live log.
        // Branching truncated the old redo tail, and both views see the replacement.
        if (std::holds_alternative<HistoryView>(listed.view())) {
            const HistoryView& history = std::get<HistoryView>(listed.view());
            CHECK(history.cursor.get().position == 1);
            CHECK(history.cursor.get().depth == 3);
            CHECK(history.entries.get().size() == 3);
            CHECK(history.entries.get()[2].commit == branch_commit);
        }
        if (happened_with<event::CheckedOut>(jumped)) {
            const HistoryView& timeline = std::get<event::CheckedOut>(jumped.event()).timeline;
            CHECK(timeline.cursor.get().position == 1);
            CHECK(timeline.cursor.get().depth == 3);
            CHECK(timeline.entries.get()[2].commit == branch_commit);
        }
    }

    // `history` has a screen-sized default cap while still reporting the total depth and
    // exposing the baseline/head ids needed to navigate the full branch.
    {
        Document capped_document;
        Editor capped_editor(capped_document);
        FileSystem capped_file_system(capped_document);
        Planner capped_planner(capped_document, capped_editor, capped_file_system);
        CHECK(capped_planner.dispatch(Init{}).ok());
        const CommitId baseline = capped_document.commit_id();
        CHECK(capped_planner
                  .dispatch(Create{CreateRect{"r", units(0), units(0), units(1), units(1), std::nullopt}})
                  .ok());
        for (std::size_t step = 1; step <= Editor::default_history_limit + 5; ++step) {
            CHECK(capped_planner
                      .dispatch(Move{SvgIdRef{"r"}, units(static_cast<float>(step)), units(0)})
                      .ok());
        }

        const Outcome capped = capped_planner.dispatch(ShowHistory{});
        CHECK(capped.ok());
        if (std::holds_alternative<HistoryView>(capped.view())) {
            const HistoryView& history = std::get<HistoryView>(capped.view());
            const event::HistoryCursor& cursor = history.cursor.get();
            const event::HistoryEntries& entries = history.entries.get();
            CHECK(cursor.baseline == baseline);
            CHECK(cursor.head == capped_document.commit_id());
            CHECK(cursor.depth == Editor::default_history_limit + 6);
            CHECK(history.limit == Editor::default_history_limit);
            CHECK(entries.size() == Editor::default_history_limit + 6);
            if (!entries.empty()) {
                CHECK(entries.front().position == 1);
                CHECK(entries.back().position == 26);
            }
        }

        const Outcome checkout_default = capped_planner.dispatch(Checkout{baseline});
        CHECK(happened_with<event::CheckedOut>(checkout_default));
        if (happened_with<event::CheckedOut>(checkout_default)) {
            const event::CheckedOut& checkout = std::get<event::CheckedOut>(checkout_default.event());
            CHECK(checkout.timeline.limit == Editor::default_history_limit);
            CHECK(checkout.timeline.entries.get().size() == Editor::default_history_limit + 6);
        }
    }

    // A structural edit is attributed to every stored row whose payload changed. Moving
    // the back child to the front rewrites its links, both neighbours, and the root's
    // child-list endpoints, so all three rows have a retained predecessor.
    {
        Document edge_document;
        Editor edge_editor(edge_document);
        FileSystem edge_files(edge_document);
        Planner edge_planner(edge_document, edge_editor, edge_files);
        CHECK(edge_planner.dispatch(Init{}).ok());
        CHECK(edge_planner
                  .dispatch(Create{CreateGroup{"first-child"}})
                  .ok());
        CHECK(edge_planner
                  .dispatch(Create{CreateGroup{"second-child"}})
                  .ok());
        CHECK(edge_planner.dispatch(Front{SvgIdRef{"first-child"}}).ok());

        for (const std::string_view id :
             {"first-child", "second-child", "svg"}) {
            const NodeRef reference =
                id == "svg" ? NodeRef{RootRef{}} : NodeRef{SvgIdRef{std::string{id}}};
            const Outcome change = edge_planner.dispatch(HasChanged{reference});
            CHECK(change.ok());
            if (std::holds_alternative<ChangeView>(change.view())) {
                CHECK(std::get<ChangeView>(change.view()).changed);
            }
        }

        edge_document.clear_history();
        const Outcome baseline =
            edge_planner.dispatch(HasChanged{SvgIdRef{"first-child"}});
        CHECK(baseline.ok());
        if (std::holds_alternative<ChangeView>(baseline.view())) {
            CHECK(!std::get<ChangeView>(baseline.view()).changed);
        }

        CHECK(edge_planner.dispatch(Delete{SvgIdRef{"first-child"}}).ok());
        CHECK(refused_with<fault::MissingShape>(
            edge_planner.dispatch(HasChanged{SvgIdRef{"first-child"}})));
    }

    if (failures != 0) {
        std::printf("pipeline: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("pipeline: all checks passed\n");
    return 0;
}
