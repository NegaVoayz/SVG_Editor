#include "pipeline_test_shared.hh"

int main() {
    pipeline_test::Pipeline pipeline;
    pipeline_test::test_startup(pipeline);
    pipeline_test::test_change_views(pipeline);
    pipeline_test::test_reattach_and_show(pipeline);
    pipeline_test::test_show_layer(pipeline);
    pipeline_test::test_show_box(pipeline);
    pipeline_test::test_root_tree(pipeline);
    pipeline_test::test_subtree_tree(pipeline);
    pipeline_test::test_undo_redo_created(pipeline);

    pipeline_test::test_refused_context(pipeline);
    pipeline_test::test_refused_edits(pipeline);
    pipeline_test::test_duplicate_ids(pipeline);
    pipeline_test::test_cascade_move(pipeline);
    pipeline_test::test_leaf_transform(pipeline);
    pipeline_test::test_transform_chain(pipeline);
    pipeline_test::test_through_scale(pipeline);
    pipeline_test::test_scale_through_scale(pipeline);
    pipeline_test::test_nested_transform(pipeline);
    pipeline_test::test_leaf_edit_scopes(pipeline);
    pipeline_test::test_restricted_group(pipeline);
    pipeline_test::test_group_transform_edit(pipeline);
    pipeline_test::test_empty_group(pipeline);
    pipeline_test::test_unit_conversion(pipeline);
    pipeline_test::test_incompatible_units(pipeline);

    pipeline_test::test_create_shapes(pipeline);
    pipeline_test::test_created_text_content(pipeline);
    pipeline_test::test_line_and_ellipse(pipeline);
    pipeline_test::test_container_scale(pipeline);
    pipeline_test::test_leaf_scale(pipeline);
    pipeline_test::test_leaf_scale_scopes(pipeline);
    pipeline_test::test_restricted_scale(pipeline);
    pipeline_test::test_group_transform_scale(pipeline);
    pipeline_test::test_shape_scale(pipeline);
    pipeline_test::test_shape_stroke_scale(pipeline);
    pipeline_test::test_grouping(pipeline);
    pipeline_test::test_order(pipeline);
    pipeline_test::test_set_x(pipeline);
    pipeline_test::test_undo_set_x(pipeline);
    pipeline_test::test_set_refusals(pipeline);
    pipeline_test::test_set_paint(pipeline);
    pipeline_test::test_paint_values(pipeline);
    pipeline_test::test_transform_attr(pipeline);
    pipeline_test::test_set_root_width(pipeline);
    pipeline_test::test_set_rect_width(pipeline);
    pipeline_test::test_unknown_attrs(pipeline);
    pipeline_test::test_set_text(pipeline);
    pipeline_test::test_text_content_direct(pipeline);
    pipeline_test::test_text_alias(pipeline);

    pipeline_test::test_cycles(pipeline);
    pipeline_test::test_canvas_checkpoint(pipeline);
    pipeline_test::test_canvas_payload(pipeline);
    pipeline_test::test_save(pipeline);
    pipeline_test::test_reinitialize(pipeline);
    pipeline_test::test_top_level_ungroup(pipeline);
    pipeline_test::test_nonfinite(pipeline);

    pipeline_test::test_turned_default_move();
    pipeline_test::test_turned_params_move();
    pipeline_test::test_turned_leaf_move();
    pipeline_test::test_turned_leaf_scale();
    pipeline_test::run_history_tests();
    pipeline_test::test_history_default_cap();
    pipeline_test::test_history_structural_change();

    if (pipeline_test::failures != 0) {
        std::printf("pipeline: %d check(s) failed\n",
                    pipeline_test::failures);
        return 1;
    }
    std::printf("pipeline: all checks passed\n");
    return 0;
}
