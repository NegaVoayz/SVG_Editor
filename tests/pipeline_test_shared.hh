#pragma once

// The pipeline test helpers are shared by scenario files so each compiled unit stays
// below the repository's file-size limit without changing what the test exercises.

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

namespace pipeline_test {

inline int failures = 0;

inline std::vector<Id> child_ids(const Document& document, Id parent) {
    return document.children(parent) | std::ranges::to<std::vector<Id>>();
}

// The view vocabulary deliberately cannot expose Model's storage links.
static_assert(!Linked<ElementShape>);
static_assert(!Linked<ContainerShape>);
static_assert(!Linked<TextShape>);
static_assert(!Linked<CharacterView>);

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

inline LengthPercentage units(float value) {
    return Length{value, Length::Unit::UserUnit};
}

inline std::optional<Shape::Rect> rect_of(const ElementShape& element) {
    if (!std::holds_alternative<Shape>(element.data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(element.data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) return std::nullopt;
    return std::get<Shape::Rect>(shape.specific);
}

inline std::optional<Shape::Rect> rect_of(const NodeShape& shape) {
    if (std::holds_alternative<ElementShape>(shape)) {
        return rect_of(std::get<ElementShape>(shape));
    }
    return std::nullopt;
}

inline std::optional<Shape::Rect> rect_of(const Node& payload) {
    if (!std::holds_alternative<SVGNode>(payload)) return std::nullopt;
    const SVGNode& element = std::get<SVGNode>(payload);
    if (!std::holds_alternative<Shape>(element.data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(element.data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) {
        return std::nullopt;
    }
    return std::get<Shape::Rect>(shape.specific);
}

// The row of one element of a tree view, found by its SVG id.
inline std::optional<ElementShape> node_in(const Outcome& outcome,
                                           std::string_view svg_id) {
    if (!std::holds_alternative<TreeView>(outcome.view())) return std::nullopt;
    for (const TreeRow& row : std::get<TreeView>(outcome.view()).rows) {
        if (row.shape.identity_attr.id == svg_id) return row.shape;
    }
    return std::nullopt;
}

inline std::optional<Transform> transform_in(const Outcome& outcome,
                                             std::string_view svg_id) {
    if (!std::holds_alternative<TreeView>(outcome.view())) return std::nullopt;
    for (const TreeRow& row : std::get<TreeView>(outcome.view()).rows) {
        if (row.shape.identity_attr.id == svg_id) return row.transform;
    }
    return std::nullopt;
}

template<typename Failure>
bool refused_with(const Outcome& outcome) {
    return !outcome.ok() &&
           std::holds_alternative<Failure>(outcome.refusal());
}

template<typename Happening>
bool happened_with(const Outcome& outcome) {
    return outcome.ok() && std::holds_alternative<Event>(outcome.result) &&
           std::holds_alternative<Happening>(std::get<Event>(outcome.result));
}

inline std::optional<TouchedKind> kind_of(const TouchedNodes& touched, Id id) {
    for (const TouchedNode& change : touched) {
        if (change.node == id) return change.kind;
    }
    return std::nullopt;
}

// The backend exposes one level at a time. Pipeline tests retain their whole-tree
// assertions by explicitly walking those two read intents here.
inline Outcome show_tree(Planner& planner, const NodeRef& start) {
    const Outcome shown = planner.dispatch(Show{start});
    if (!shown.ok()) return shown;
    const auto* root = std::get_if<NodeView>(&shown.view());
    if (root == nullptr ||
        !std::holds_alternative<ElementShape>(root->shape)) {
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

inline std::optional<Color> fill_of(const ElementShape& element) {
    const std::optional<Paint>& paint = element.paint_attr.fill;
    if (!paint || !std::holds_alternative<Color>(*paint)) return std::nullopt;
    return std::get<Color>(*paint);
}

struct Pipeline {
    Document document;
    Editor editor{document};
    FileSystem file_system{document};
    Planner planner{document, editor, file_system};
};

void test_startup(Pipeline& pipeline);
void test_change_views(Pipeline& pipeline);
void test_reattach_and_show(Pipeline& pipeline);
void test_show_layer(Pipeline& pipeline);
void test_show_box(Pipeline& pipeline);
void test_root_tree(Pipeline& pipeline);
void test_subtree_tree(Pipeline& pipeline);
void test_undo_redo_created(Pipeline& pipeline);

void test_refused_context(Pipeline& pipeline);
void test_refused_edits(Pipeline& pipeline);
void test_duplicate_ids(Pipeline& pipeline);
void test_cascade_move(Pipeline& pipeline);
void test_leaf_transform(Pipeline& pipeline);
void test_transform_chain(Pipeline& pipeline);
void test_through_scale(Pipeline& pipeline);
void test_scale_through_scale(Pipeline& pipeline);
void test_nested_transform(Pipeline& pipeline);

void test_leaf_edit_scopes(Pipeline& pipeline);
void test_restricted_group(Pipeline& pipeline);
void test_group_transform_edit(Pipeline& pipeline);
void test_empty_group(Pipeline& pipeline);
void test_unit_conversion(Pipeline& pipeline);
void test_incompatible_units(Pipeline& pipeline);

void test_create_shapes(Pipeline& pipeline);
void test_created_text_content(Pipeline& pipeline);
void test_line_and_ellipse(Pipeline& pipeline);
void test_container_scale(Pipeline& pipeline);
void test_leaf_scale(Pipeline& pipeline);
void test_leaf_scale_scopes(Pipeline& pipeline);
void test_restricted_scale(Pipeline& pipeline);
void test_group_transform_scale(Pipeline& pipeline);
void test_shape_scale(Pipeline& pipeline);
void test_shape_stroke_scale(Pipeline& pipeline);

void test_grouping(Pipeline& pipeline);
void test_order(Pipeline& pipeline);
void test_set_x(Pipeline& pipeline);
void test_undo_set_x(Pipeline& pipeline);
void test_set_refusals(Pipeline& pipeline);
void test_set_paint(Pipeline& pipeline);
void test_paint_values(Pipeline& pipeline);
void test_transform_attr(Pipeline& pipeline);
void test_set_root_width(Pipeline& pipeline);
void test_set_rect_width(Pipeline& pipeline);
void test_unknown_attrs(Pipeline& pipeline);
void test_set_text(Pipeline& pipeline);
void test_text_content_direct(Pipeline& pipeline);
void test_text_alias(Pipeline& pipeline);

void test_cycles(Pipeline& pipeline);
void test_canvas_checkpoint(Pipeline& pipeline);
void test_canvas_payload(Pipeline& pipeline);
void test_save(Pipeline& pipeline);
void test_reinitialize(Pipeline& pipeline);
void test_top_level_ungroup(Pipeline& pipeline);
void test_nonfinite(Pipeline& pipeline);

void test_turned_default_move();
void test_turned_params_move();
void test_turned_leaf_move();
void test_turned_leaf_scale();

void run_history_tests();
void test_history_default_cap();
void test_history_structural_change();

}  // namespace pipeline_test

#define CHECK(condition)                                                       \
    ::pipeline_test::check((condition), #condition, __LINE__)
