# The integration test drives the pipeline the way a front end does: one typed
# intent goes in at the Planner and is served by Model or by the Editor. Parsing is
# not in here - that is the text front end's, and it has its own test.
add_executable(pipeline_test
    pipeline_test.cc
    pipeline_test_context.cc
    pipeline_test_core.cc
    pipeline_test_edit.cc
    pipeline_test_history.cc
    pipeline_test_history_extra.cc
    pipeline_test_scopes.cc
    pipeline_test_set.cc
    pipeline_test_transforms.cc
    pipeline_test_vocabulary.cc)
target_link_libraries(pipeline_test PRIVATE SvgEditor::Planner SvgEditor::Warnings)
# the "open a file that does exist" check needs the source tree by name, and the
# build directory sits at a depth the test should not have to know about
target_compile_definitions(pipeline_test PRIVATE SVG_EDITOR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME pipeline COMMAND pipeline_test)

set(EMPTY_PLUGIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/empty-plugins")
file(MAKE_DIRECTORY "${EMPTY_PLUGIN_DIR}")

# The front-end vocabulary is the list under test, so every create kind is parsed and
# dispatched through the real pipeline and must advance exactly one history position.
add_executable(create_atomicity_test create_atomicity_test.cc)
target_compile_definitions(create_atomicity_test PRIVATE
    SVG_EDITOR_BASIC_PLUGIN_DIR="$<TARGET_FILE_DIR:SvgEditorBasicPlugin>")
target_link_libraries(create_atomicity_test PRIVATE
    SvgEditor::Plugin
    SvgEditor::Planner
    SvgEditor::Warnings)
add_dependencies(create_atomicity_test SvgEditorBasicPlugin)
add_test(NAME create_atomicity COMMAND create_atomicity_test)

# Every mutating verb gets the same one-history-step check. History navigation is checked
# separately because it moves the checkout without adding a block.
add_executable(transaction_atomicity_test transaction_atomicity_test.cc)
target_link_libraries(transaction_atomicity_test PRIVATE
    SvgEditor::Planner
    SvgEditor::Warnings)
add_test(NAME transaction_atomicity COMMAND transaction_atomicity_test)

# Translator flows share one staged tree, may branch on earlier reads, and commit or roll
# back exactly once at the top level.
add_executable(flow_test
    flow_test.cc
    flow_test_commands.cc)
target_compile_definitions(flow_test PRIVATE
    SVG_EDITOR_BASIC_PLUGIN_DIR="$<TARGET_FILE_DIR:SvgEditorBasicPlugin>")
target_link_libraries(flow_test PRIVATE
    SvgEditor::Interpreter
    SvgEditor::Plugin
    SvgEditor::Planner
    SvgEditor::Warnings)
add_dependencies(flow_test SvgEditorBasicPlugin)
add_test(NAME flow COMMAND flow_test)

# The box is an integration test for the full interpreter path: frontend operation,
# plugin translation, one backend transaction, IR projection, and round-trip rebuild.
set(INTERPRETER_PLUGIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/interpreter-plugins")
add_custom_target(interpreter_test_plugins
    COMMAND ${CMAKE_COMMAND} -E make_directory "${INTERPRETER_PLUGIN_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:SvgEditorBasicPlugin>"
        "$<TARGET_FILE:SvgEditorBoxPlugin>"
        "$<TARGET_FILE:SvgEditorMatchPlugin>"
        "$<TARGET_FILE:SvgEditorStarPlugin>"
        "${INTERPRETER_PLUGIN_DIR}"
    DEPENDS SvgEditorBasicPlugin SvgEditorBoxPlugin SvgEditorMatchPlugin
            SvgEditorStarPlugin)

add_executable(interpreter_box_test
    interpreter_box_test.cc
    interpreter_box_test_create.cc
    interpreter_box_test_properties.cc
    interpreter_box_test_structure.cc
    interpreter_box_test_persistence.cc)
target_compile_definitions(interpreter_box_test PRIVATE
    SVG_EDITOR_BOX_PLUGIN_DIR="${INTERPRETER_PLUGIN_DIR}"
    SVG_EDITOR_BOX_TEST_FILE="${CMAKE_CURRENT_BINARY_DIR}/interpreter_box.svg")
target_link_libraries(interpreter_box_test PRIVATE
    SvgEditor::Plugin
    SvgEditor::Planner
    SvgEditor::Warnings)
add_dependencies(interpreter_box_test interpreter_test_plugins)
add_test(NAME interpreter_box COMMAND interpreter_box_test)

add_executable(interpreter_match_test
    interpreter_match_test.cc
    interpreter_match_test_create.cc
    interpreter_match_test_properties.cc
    interpreter_match_test_structure.cc)
target_compile_definitions(interpreter_match_test PRIVATE
    SVG_EDITOR_MATCH_PLUGIN_DIR="${INTERPRETER_PLUGIN_DIR}"
    SVG_EDITOR_MATCH_TEST_FILE="${CMAKE_CURRENT_BINARY_DIR}/interpreter_match.svg")
target_link_libraries(interpreter_match_test PRIVATE
    SvgEditor::Plugin
    SvgEditor::Planner
    SvgEditor::Warnings)
add_dependencies(interpreter_match_test interpreter_test_plugins)
add_test(NAME interpreter_match COMMAND interpreter_match_test)

# the rule the target graph no longer expresses: no module outside Model/ may use
# MVCCHive, so the sources are read rather than the link lines
add_test(NAME layering
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckLayering.cmake)

# The repository-wide function-size and cyclomatic-complexity gate. It parses the JSON
# report as well as invoking omen's native gate so line counts cannot be omitted.
add_test(NAME complexity
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -P ${CMAKE_SOURCE_DIR}/cmake/CheckComplexity.cmake)
set_tests_properties(complexity PROPERTIES LABELS "architecture")

set(compile_failure_cases
    missing_catalog_slot
    missing_editor_binding
    missing_intent_callback
    unknown_field)
set(compile_failure_markers
    "MISSING_CATALOG_SLOT_MARKER"
    "no Editor binding exists for this Set field"
    "MISSING_INTENT_CALLBACK_MARKER"
    "UNKNOWN_FIELD_FALLBACK_MARKER")
foreach(case IN LISTS compile_failure_cases)
    list(FIND compile_failure_cases "${case}" contract_index)
    list(GET compile_failure_markers "${contract_index}" expected)
    add_test(NAME compile_fail_${case}
        COMMAND ${CMAKE_COMMAND}
            "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DCXX_COMPILER_ID=${CMAKE_CXX_COMPILER_ID}"
            "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
            "-DBINARY_DIR=${CMAKE_BINARY_DIR}"
            "-DCASE=${case}"
            "-DEXPECT=${expected}"
            -P "${CMAKE_SOURCE_DIR}/cmake/CheckCompileFailure.cmake")
    set_tests_properties(compile_fail_${case} PROPERTIES
        LABELS "compile-contract")
endforeach()

# The submission's mechanical self-check: documentation links, source references,
# recorded measurements and selected command transcripts are compared with the tree and
# the freshly generated CTest index.
add_test(NAME consistency
    COMMAND ${CMAKE_COMMAND}
        "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "-DBINARY_DIR=${CMAKE_BINARY_DIR}"
        "-DCTEST_COMMAND=${CMAKE_CTEST_COMMAND}"
        "-DCLI=$<TARGET_FILE:Cli>"
        -P ${CMAKE_SOURCE_DIR}/cmake/CheckDocumentation.cmake)

# The cli on its own: every run starts without a document, so `init` is the first
# instruction of a session and a chain of instructions is handed over in one argument.
add_test(NAME cli_no_document COMMAND $<TARGET_FILE:Cli> "tree")
set_tests_properties(cli_no_document PROPERTIES PASS_REGULAR_EXPRESSION
    "error: no document. use 'init' or 'read' first")

add_test(NAME cli_tree COMMAND $<TARGET_FILE:Cli> "init; tree")
set_tests_properties(cli_tree PROPERTIES
    PASS_REGULAR_EXPRESSION "svg .800 x 600 user units."
    FAIL_REGULAR_EXPRESSION "\\[(view|context|unknown|parse|failed|change)\\]")

add_test(NAME cli_chain COMMAND $<TARGET_FILE:Cli> "init; create g layer; tree")
set_tests_properties(cli_chain PROPERTIES PASS_REGULAR_EXPRESSION "g#layer")

add_test(NAME cli_shape
    COMMAND $<TARGET_FILE:Cli>
        "init; create g layer; create rect box 0 0 10 10 #ff0000; addto layer box; move box 5 5 params restrict; tree")
set_tests_properties(cli_shape PROPERTIES PASS_REGULAR_EXPRESSION "└── rect#box +x=5 y=5 w=10 h=10 fill=#ff0000")

set_tests_properties(cli_shape PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#box[ ]+x=5 y=5 w=10 h=10 fill=#ff0000")

add_test(NAME cli_polygon
    COMMAND $<TARGET_FILE:Cli>
        "init; create polygon tri \"0,0 10,0 5,10\" red; move tri 2 3 params restrict; set tri points \"0,0 20,0 10,20\"; show tri")
set_tests_properties(cli_polygon PROPERTIES PASS_REGULAR_EXPRESSION
    "polygon#tri  parent=svg\n  points=\"0,0 20,0 10,20\"\n  fill=red")

add_test(NAME cli_polygon_bare
    COMMAND $<TARGET_FILE:Cli>
        "init; create polygon bare 0 0 10 0 5 10 red; show bare")
set_tests_properties(cli_polygon_bare PROPERTIES PASS_REGULAR_EXPRESSION
    "polygon#bare  parent=svg\n  points=\"0,0 10,0 5,10\"\n  fill=red")

add_test(NAME cli_polygon_invalid
    COMMAND $<TARGET_FILE:Cli> "init; create polygon pair \"0,0 10,0\"")
set_tests_properties(cli_polygon_invalid PROPERTIES PASS_REGULAR_EXPRESSION
    "a polygon needs at least three coordinate pairs")

add_test(NAME cli_polygon_set_invalid
    COMMAND $<TARGET_FILE:Cli>
        "init; create polygon tri \"0,0 10,0 5,10\"; set tri points \"0,0\"; show tri")
set_tests_properties(cli_polygon_set_invalid PROPERTIES
    PASS_REGULAR_EXPRESSION "a polygon needs at least three coordinate pairs"
    FAIL_REGULAR_EXPRESSION "updated: points|points=\"0,0\"")

add_test(NAME cli_polygon_read_invalid
    COMMAND $<TARGET_FILE:Cli> "read ${CMAKE_SOURCE_DIR}/tests/fixtures/two-point-polygon.svg")
set_tests_properties(cli_polygon_read_invalid PROPERTIES PASS_REGULAR_EXPRESSION
    "invalid value \"0,0 10,0\" for points on <polygon>")

add_test(NAME cli_polygon_roundtrip
    COMMAND $<TARGET_FILE:Cli>
        "init; create polygon tri \"0,0 10,0 5,10\" blue; save ${CMAKE_CURRENT_BINARY_DIR}/polygon.svg; read ${CMAKE_CURRENT_BINARY_DIR}/polygon.svg; show tri")
set_tests_properties(cli_polygon_roundtrip PROPERTIES PASS_REGULAR_EXPRESSION
    "saved to .*polygon\\.svg \\(1 element\\)\nread .*polygon\\.svg \\(1 element\\)\npolygon#tri  parent=svg\n  points=\"0,0 10,0 5,10\"\n  fill=blue")

add_test(NAME cli_opacity
    COMMAND $<TARGET_FILE:Cli>
        "init; create rect r 0 0 1 1; set r opacity 0.5; save ${CMAKE_CURRENT_BINARY_DIR}/opacity.svg; read ${CMAKE_CURRENT_BINARY_DIR}/opacity.svg; show r")
set_tests_properties(cli_opacity PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#r updated: opacity=0\\.5\nsaved to .*opacity\\.svg \\(1 element\\)\nread .*opacity\\.svg \\(1 element\\)\nrect#r  parent=svg\n  x=0 y=0 w=1 h=1\n  opacity=0\\.5")

add_test(NAME cli_opacity_out_of_range
    COMMAND $<TARGET_FILE:Cli>
        "init; create rect r 0 0 1 1; set r opacity 1.5; show r")
set_tests_properties(cli_opacity_out_of_range PROPERTIES
    PASS_REGULAR_EXPRESSION "error: opacity must be between 0 and 1, not 1\\.5"
    FAIL_REGULAR_EXPRESSION "opacity=1\\.5")

# `move` and `scale` can change a leaf's transform, a leaf's own params, or a
# container's descendants' params. The mismatched combinations are refused.
add_test(NAME cli_move_transform
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 10 10; move r 5 0 transform; show r")
set_tests_properties(cli_move_transform PROPERTIES PASS_REGULAR_EXPRESSION "transform=translate\\(5 0\\)")

add_test(NAME cli_move_restrict_params
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 10 10; move r 5 0 params restrict; show r")
set_tests_properties(cli_move_restrict_params PROPERTIES PASS_REGULAR_EXPRESSION "x=5 y=0 w=10 h=10")

add_test(NAME cli_move_cascade_rect
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create rect r 0 0 10 10 in g1; move g1 2 3 cascade; tree")
set_tests_properties(cli_move_cascade_rect PROPERTIES PASS_REGULAR_EXPRESSION "x=2 y=3 w=10 h=10")

add_test(NAME cli_move_cascade_text
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create text t 5 6 \"hi\" in g1; move g1 2 3; tree")
set_tests_properties(cli_move_cascade_text PROPERTIES PASS_REGULAR_EXPRESSION "\\(7,9\\) text=\"hi\"")

add_test(NAME cli_move_cascade_text_children COMMAND $<TARGET_FILE:Cli>
    "read ${CMAKE_SOURCE_DIR}/tests/fixtures/mixed-text.svg; move svg 2 3; tree")
set_tests_properties(cli_move_cascade_text_children PROPERTIES PASS_REGULAR_EXPRESSION "\\(2,23\\)")

add_test(NAME cli_scale_cascade
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create rect r 0 0 10 10 in g1; scale g1 2; tree")
set_tests_properties(cli_scale_cascade PROPERTIES PASS_REGULAR_EXPRESSION "x=0 y=0 w=20 h=20")

add_test(NAME cli_scale_transform
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 10 10; scale r 2 transform; show r")
set_tests_properties(cli_scale_transform PROPERTIES PASS_REGULAR_EXPRESSION "transform=scale\\(2 2\\)")

add_test(NAME cli_scale_result COMMAND $<TARGET_FILE:Cli>
    "init; create circle c1 10 10 5; scale c1 2 params restrict")
set_tests_properties(cli_scale_result PROPERTIES PASS_REGULAR_EXPRESSION "circle#c1 scaled by 2")

add_test(NAME cli_move_cascade_leaf
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 1 1; move r 1 1 cascade")
set_tests_properties(cli_move_cascade_leaf PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#r moved by \\(1, 1\\)")

add_test(NAME cli_move_default_leaf
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 1 1; move r 1 1")
set_tests_properties(cli_move_default_leaf PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#r moved by \\(1, 1\\)")

add_test(NAME cli_move_restrict_container
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create rect r 0 0 1 1 in g1; move g1 0 100 restrict")
set_tests_properties(cli_move_restrict_container PROPERTIES PASS_REGULAR_EXPRESSION
    "g#g1 moved by \\(0, 100\\)")

add_test(NAME cli_move_empty_container
    COMMAND $<TARGET_FILE:Cli> "init; create g g1; move g1 1 1 restrict")
set_tests_properties(cli_move_empty_container PROPERTIES PASS_REGULAR_EXPRESSION
    "error: cannot move or scale an empty group: g#g1")

add_test(NAME cli_move_transform_container
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create rect r 0 0 1 1 in g1; move g1 0 100 transform; show g1")
set_tests_properties(cli_move_transform_container PROPERTIES PASS_REGULAR_EXPRESSION
    "transform=translate\\(0 100\\)")

# A node that already has a transform is a coordinate-system boundary: the default move
# belongs in front of that transform, in the parent's space, not inside the rotated params.
add_test(NAME cli_move_transformed_container_default
    COMMAND $<TARGET_FILE:Cli>
        "init; create g gR; create rect a 0 0 10 10 in gR; set gR transform \"rotate(90)\"; move gR 10 0; show gR")
set_tests_properties(cli_move_transformed_container_default PROPERTIES PASS_REGULAR_EXPRESSION
    "g#gR moved by \\(10, 0\\)")

add_test(NAME cli_move_transformed_container_chain
    COMMAND $<TARGET_FILE:Cli>
        "init; create g gR; create rect a 0 0 10 10 in gR; set gR transform \"rotate(90)\"; move gR 10 0; show gR")
set_tests_properties(cli_move_transformed_container_chain PROPERTIES PASS_REGULAR_EXPRESSION
    "transform=translate\\(10 0\\) rotate\\(90\\)")

add_test(NAME cli_move_transformed_container_params
    COMMAND $<TARGET_FILE:Cli>
        "init; create g gR; create rect a 0 0 10 10 in gR; set gR transform \"rotate(90)\"; move gR 10 0 params cascade; show a")
set_tests_properties(cli_move_transformed_container_params PROPERTIES PASS_REGULAR_EXPRESSION
    "x=0 y=0 w=10 h=10")

add_test(NAME cli_scale_transform_container
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create rect r 0 0 1 1 in g1; scale g1 2 transform; show g1")
set_tests_properties(cli_scale_transform_container PROPERTIES PASS_REGULAR_EXPRESSION
    "transform=scale\\(2 2\\)")

add_test(NAME cli_move_transform_scope
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 1 1; move r 1 1 transform cascade")
set_tests_properties(cli_move_transform_scope PROPERTIES PASS_REGULAR_EXPRESSION
    "error: transform does not take cascade or restrict")

# `show` names the node's parent on the heading line, not only its own attributes.
add_test(NAME cli_show_parent
    COMMAND $<TARGET_FILE:Cli> "init; create g markers; create circle c1 100 100 20 red in markers; show c1")
set_tests_properties(cli_show_parent PROPERTIES PASS_REGULAR_EXPRESSION "circle#c1  parent=g#markers")

# `set` names one attribute by its spelling and leaves the rest of the line to the value
# syntax that name implies
add_test(NAME cli_set
    COMMAND $<TARGET_FILE:Cli> "init; create rect box 0 0 10 10; set box x 5; set box fill #00ff00; set box stroke-width 2; tree")
set_tests_properties(cli_set PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#box +x=5 y=0 w=10 h=10 fill=#00ff00 stroke-width=2")

add_test(NAME cli_set_result COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; set r fill red; set r class \"layer one\"")
set_tests_properties(cli_set_result PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#r updated: fill=red\nrect#r updated: class=\"layer one\"")

add_test(NAME cli_set_transform_rotate_center
    COMMAND $<TARGET_FILE:Cli>
        "init; create rect box 0 0 10 10; set box transform \"rotate(30 10 20)\"; show box")
set_tests_properties(cli_set_transform_rotate_center PROPERTIES PASS_REGULAR_EXPRESSION
    "transform=translate\\(11.339746 -2.320507\\) rotate\\(30\\)")

add_test(NAME cli_set_transform_skew
    COMMAND $<TARGET_FILE:Cli> "init; create rect box 0 0 10 10; set box transform \"skewX(15)\"; show box")
set_tests_properties(cli_set_transform_skew PROPERTIES PASS_REGULAR_EXPRESSION
    "transform=skewX\\(15\\)")

add_test(NAME cli_set_transform_skew_y
    COMMAND $<TARGET_FILE:Cli> "init; create rect box 0 0 10 10; set box transform \"skewY(15)\"; show box")
set_tests_properties(cli_set_transform_skew_y PROPERTIES PASS_REGULAR_EXPRESSION
    "transform=skewY\\(15\\)")

add_test(NAME cli_set_transform_result
    COMMAND $<TARGET_FILE:Cli> "init; create rect box 0 0 10 10; set box transform \"skewY(15)\"")
set_tests_properties(cli_set_transform_result PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#box updated: transform=skewY\\(15\\)")

add_test(NAME cli_set_transform_matrix
    COMMAND $<TARGET_FILE:Cli> "init; create rect box 0 0 10 10; set box transform \"matrix(1 0 0 1 5 6)\"; show box")
set_tests_properties(cli_set_transform_matrix PROPERTIES PASS_REGULAR_EXPRESSION "transform=translate\\(5 6\\)")

# an attribute the node does not carry is refused with its own spelling
add_test(NAME cli_unknown_attribute COMMAND $<TARGET_FILE:Cli> "init; create circle dot 1 1 1; set dot x 5")
set_tests_properties(cli_unknown_attribute PROPERTIES PASS_REGULAR_EXPRESSION
    "error: plugin \"svg-editor\\.basic\": unknown attribute: x")

# the drawing is what a text element's content is printed in the line of, and the line
# under a last child hangs from spaces rather than bars
add_test(NAME cli_text COMMAND $<TARGET_FILE:Cli> "init; create text title 20 40 \"My Diagram\"; tree")
set_tests_properties(cli_text PROPERTIES PASS_REGULAR_EXPRESSION "\\(20,40\\) text=\"My Diagram\"")

# `text` is the UI attribute for the PlainText child of a text element.
add_test(NAME cli_set_text
    COMMAND $<TARGET_FILE:Cli> "init; create text title 20 40 \"My Diagram\"; set title text \"My Diagram v2\"; tree")
set_tests_properties(cli_set_text PROPERTIES PASS_REGULAR_EXPRESSION "text=\"My Diagram v2\"")

add_test(NAME cli_set_text_result COMMAND $<TARGET_FILE:Cli>
    "init; create text t 0 0 \"old\"; set t text \"Hello World\"")
set_tests_properties(cli_set_text_result PROPERTIES PASS_REGULAR_EXPRESSION
    "text#t updated: text=\"Hello World\"")

# The character data is printed after the text element's paint attributes.
add_test(NAME cli_text_content_last COMMAND $<TARGET_FILE:Cli>
    "init; create text t 20 40 \"hello\"; set t fill red; tree")
set_tests_properties(cli_text_content_last PROPERTIES PASS_REGULAR_EXPRESSION
    "\\(20,40\\) fill=red text=\"hello\"")

# Deleting a leaf does not claim a subtree went with it, and answers have no route label.
add_test(NAME cli_delete_leaf
    COMMAND $<TARGET_FILE:Cli> "init; create rect box 0 0 1 1; delete box")
set_tests_properties(cli_delete_leaf PROPERTIES
    PASS_REGULAR_EXPRESSION "rect#box deleted"
    FAIL_REGULAR_EXPRESSION "under it|\\[[a-z]+\\]")

# Character data is not a user-visible node: deleting a text element that holds only
# its words is still a leaf delete.
add_test(NAME cli_delete_text_leaf
    COMMAND $<TARGET_FILE:Cli> "init; create text title 0 0 \"hello\"; delete title")
set_tests_properties(cli_delete_text_leaf PROPERTIES
    PASS_REGULAR_EXPRESSION "text#title deleted"
    FAIL_REGULAR_EXPRESSION "under it")

# In mixed content only the element child counts; the words on either side of it are
# part of the text element, not nodes of their own.
add_test(NAME cli_delete_mixed_text
    COMMAND $<TARGET_FILE:Cli>
        "read ${CMAKE_SOURCE_DIR}/tests/fixtures/mixed-text.svg; delete mixed")
set_tests_properties(cli_delete_mixed_text PROPERTIES
    PASS_REGULAR_EXPRESSION "text#mixed deleted \\(1 element\\)"
    FAIL_REGULAR_EXPRESSION "deleted \\(2 elements\\)|under it")

# A handle is the hive's internal id, so the front end leaves '#' to the SVG id syntax.
add_test(NAME cli_tree_hash_is_an_id
    COMMAND $<TARGET_FILE:Cli> "init; create text t1 5 6 \"hello\"; tree #2")
set_tests_properties(cli_tree_hash_is_an_id PROPERTIES
    PASS_REGULAR_EXPRESSION "error: no such shape: #2")

# The root is the document's svg, so both '/' and 'svg' name it. An exact id still wins.
add_test(NAME cli_root_by_element_name
    COMMAND $<TARGET_FILE:Cli> "init; create rect a 0 0 1 1 in svg; tree")
set_tests_properties(cli_root_by_element_name PROPERTIES PASS_REGULAR_EXPRESSION "rect#a")

# The root alias is reserved: `svg` is how the root is named, so no document may keep it
# as an element id.
add_test(NAME cli_reserved_root_id COMMAND $<TARGET_FILE:Cli> "init; create g svg")
set_tests_properties(cli_reserved_root_id PROPERTIES PASS_REGULAR_EXPRESSION
    "error: id \"svg\" is reserved for the root")

add_test(NAME cli_reserved_group_id COMMAND $<TARGET_FILE:Cli>
    "init; create rect a 0 0 1 1; group svg a")
set_tests_properties(cli_reserved_group_id PROPERTIES PASS_REGULAR_EXPRESSION
    "error: id \"svg\" is reserved for the root")

# A file may contain the reserved id; read renames it and says so.
add_test(NAME cli_read_reserved_id_warning COMMAND $<TARGET_FILE:Cli>
    "read ${CMAKE_SOURCE_DIR}/tests/fixtures/reserved-id.svg")
set_tests_properties(cli_read_reserved_id_warning PROPERTIES PASS_REGULAR_EXPRESSION
    "warning: id \"svg\" is reserved for the root, renamed <rect> to rect2")

add_test(NAME cli_read_reserved_id_tree COMMAND $<TARGET_FILE:Cli>
    "read ${CMAKE_SOURCE_DIR}/tests/fixtures/reserved-id.svg; tree")
set_tests_properties(cli_read_reserved_id_tree PROPERTIES PASS_REGULAR_EXPRESSION "g#g1")

# Grouping the same node twice would make the reported member count a lie.
add_test(NAME cli_group_duplicate
    COMMAND $<TARGET_FILE:Cli> "init; create rect a 0 0 1 1; group g a a")
set_tests_properties(cli_group_duplicate PROPERTIES
    PASS_REGULAR_EXPRESSION "error: duplicate node in group: a")

add_test(NAME cli_group_result COMMAND $<TARGET_FILE:Cli>
    "init; create rect a 0 0 1 1; create rect b 0 0 1 1; group gg a b")
set_tests_properties(cli_group_result PROPERTIES PASS_REGULAR_EXPRESSION
    "g#gg created \\(2 elements\\)")

add_test(NAME cli_ungroup_result COMMAND $<TARGET_FILE:Cli>
    "init; create g layer; create rect a 0 0 1 1 in layer; create rect b 0 0 1 1 in layer; group gg a b; ungroup gg")
set_tests_properties(cli_ungroup_result PROPERTIES PASS_REGULAR_EXPRESSION
    "g#gg ungrouped into g#layer \\(2 elements\\)")

add_test(NAME cli_addto_cycle_error COMMAND $<TARGET_FILE:Cli>
    "init; create g layer; create g inner in layer; addto inner layer")
set_tests_properties(cli_addto_cycle_error PROPERTIES PASS_REGULAR_EXPRESSION
    "error: cannot add a container to its own descendant: layer")

# Event answers name elements the way the tree does; the hive's numeric handle never
# appears in one.
add_test(NAME cli_no_internal_handles
    COMMAND $<TARGET_FILE:Cli>
        "init; create g g1; create rect r1 0 0 1 1 in g1; create circle c1 0 0 1 in g1; move r1 5 5 params restrict; set r1 fill red; front r1; back r1; addto g1 r1")
set_tests_properties(cli_no_internal_handles PROPERTIES
    PASS_REGULAR_EXPRESSION
        "rect#r1 moved by \\(5, 5\\)\nrect#r1 updated: fill=red\nrect#r1 moved to the front of g#g1\nrect#r1 moved to the back of g#g1\nrect#r1 moved to the end of g#g1"
    FAIL_REGULAR_EXPRESSION "#0|#[1-9][0-9]*")

add_test(NAME cli_nested COMMAND $<TARGET_FILE:Cli>
    "init; create g layer; create rect box 0 0 10 10 in layer; create circle dot 1 1 1 in layer; tree")
set_tests_properties(cli_nested PROPERTIES PASS_REGULAR_EXPRESSION
    "    ├── rect#box +x=0 y=0 w=10 h=10\n    └── circle#dot +cx=1 cy=1 r=1")

# A composite kind is one instruction: its group, outline, and label arrive together.
set_tests_properties(cli_nested PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#box[ ]+x=0 y=0 w=10 h=10")

add_test(NAME cli_create_box COMMAND $<TARGET_FILE:Cli>
    "init; create box status 10 20 120 40 \"Ready\" #00ff00; tree; history")

# The box id routes to its label.
add_test(NAME cli_box_label COMMAND $<TARGET_FILE:Cli>
    "init; create box status 0 0 10 10 \"L\"; set status content \"N\"")
set_tests_properties(cli_box_label PROPERTIES
    PASS_REGULAR_EXPRESSION "g#status updated: text=\"N\"")

# A composite cannot be dismantled by ungroup.
add_test(NAME cli_box_ungroup COMMAND $<TARGET_FILE:Cli>
    "init; create box status 0 0 10 10 \"L\"; ungroup status")
set_tests_properties(cli_box_ungroup PROPERTIES
    PASS_REGULAR_EXPRESSION "error: cannot ungroup composite shape: status")

# The composite marker is visible through both tree and show.
add_test(NAME cli_box_marker COMMAND $<TARGET_FILE:Cli>
    "init; create box status 0 0 10 10 \"L\"; show status; tree")

add_test(NAME cli_box_missing_label COMMAND $<TARGET_FILE:Cli>
    "read ${CMAKE_SOURCE_DIR}/tests/fixtures/box-without-label.svg; set b content \"x\"; set b fill red")
set_tests_properties(cli_box_missing_label PROPERTIES
    PASS_REGULAR_EXPRESSION
        "error: composite g#b has no label child\ng#b updated: fill=red"
    FAIL_REGULAR_EXPRESSION "unknown attribute")

# The marker makes a saved composite editable as one named box after it is read back.
add_test(NAME cli_create_box_roundtrip COMMAND $<TARGET_FILE:Cli>
    "init; create box status 10 20 120 40 \"Ready\" #00ff00; save ${CMAKE_CURRENT_BINARY_DIR}/cli_box.svg; read ${CMAKE_CURRENT_BINARY_DIR}/cli_box.svg; set status fill blue; show status-rect")
set_tests_properties(cli_create_box_roundtrip PROPERTIES PASS_REGULAR_EXPRESSION
    "saved to .*cli_box\\.svg \\(3 elements\\)\nread .*cli_box\\.svg \\(3 elements\\)\ng#status updated: fill=blue\nrect#status-rect  parent=g#status \\(box\\)\n  x=10 y=20 w=120 h=40\n  fill=blue")

# A derived id that is already taken leaves no group or partial child behind.
add_test(NAME cli_create_box_atomic COMMAND $<TARGET_FILE:Cli>
    "init; create rect status-rect 0 0 1 1; create box status 10 20 120 40 \"Ready\"; tree")
set_tests_properties(cli_create_box_atomic PROPERTIES
    PASS_REGULAR_EXPRESSION "error: id already exists: status-rect"
    FAIL_REGULAR_EXPRESSION "g#status")

add_test(NAME cli_box_help COMMAND $<TARGET_FILE:Cli> "help")
set_tests_properties(cli_box_help PROPERTIES PASS_REGULAR_EXPRESSION
    "create box[ ]+create a box backed by a group, rect and text")

add_test(NAME cli_match_help COMMAND $<TARGET_FILE:Cli> "help")
set_tests_properties(cli_match_help PROPERTIES PASS_REGULAR_EXPRESSION
    "create match[ ]+create a red-headed match with a yellow body")

add_test(NAME cli_create_box_without_plugin
    COMMAND ${CMAKE_COMMAND} -E env
        "SVG_EDITOR_PLUGINS_DIR=${EMPTY_PLUGIN_DIR}"
        $<TARGET_FILE:Cli>
        "init; create box status 10 20 120 40 \"Ready\"")
set_tests_properties(cli_create_box_without_plugin PROPERTIES PASS_REGULAR_EXPRESSION
    "error: unknown shape type: box")

add_test(NAME cli_create_match_without_plugin
    COMMAND ${CMAKE_COMMAND} -E env
        "SVG_EDITOR_PLUGINS_DIR=${EMPTY_PLUGIN_DIR}"
        $<TARGET_FILE:Cli>
        "init; create match m 10 20")
set_tests_properties(cli_create_match_without_plugin PROPERTIES PASS_REGULAR_EXPRESSION
    "error: unknown shape type: match")

add_test(NAME cli_marked_group_without_plugin
    COMMAND ${CMAKE_COMMAND} -E env
        "SVG_EDITOR_PLUGINS_DIR=${EMPTY_PLUGIN_DIR}"
        $<TARGET_FILE:Cli>
        "read ${CMAKE_SOURCE_DIR}/tests/fixtures/box-without-label.svg; tree")
set_tests_properties(cli_marked_group_without_plugin PROPERTIES PASS_REGULAR_EXPRESSION
    "g#b"
    FAIL_REGULAR_EXPRESSION "data-kind=box|\\(box\\)")

add_test(NAME cli_marked_match_without_plugin
    COMMAND ${CMAKE_COMMAND} -E env
        "SVG_EDITOR_PLUGINS_DIR=${EMPTY_PLUGIN_DIR}"
        $<TARGET_FILE:Cli>
        "read ${CMAKE_SOURCE_DIR}/tests/fixtures/match.svg; tree")
set_tests_properties(cli_marked_match_without_plugin PROPERTIES PASS_REGULAR_EXPRESSION
    "g#m"
    FAIL_REGULAR_EXPRESSION "data-kind=match|\\(match\\)")

# `show` sees the typed virtual entity. `tree` stays on the stored SVG structure.
set_tests_properties(cli_box_label PROPERTIES
    PASS_REGULAR_EXPRESSION "box#status updated: text=\"N\"")
set_tests_properties(cli_box_ungroup PROPERTIES
    PASS_REGULAR_EXPRESSION "error: plugin \"svg-editor\\.box\": cannot ungroup interpreted box")
set_tests_properties(cli_box_missing_label PROPERTIES
    PASS_REGULAR_EXPRESSION
        "error: plugin \"svg-editor\\.box\": box#b has no label child\nbox#b updated: fill=red"
    FAIL_REGULAR_EXPRESSION "unknown attribute")
set_tests_properties(cli_create_box_roundtrip PROPERTIES PASS_REGULAR_EXPRESSION
    "saved to .*cli_box\\.svg \\(3 elements\\)\nread .*cli_box\\.svg \\(3 elements\\)\nbox#status updated: fill=blue\nerror: no such shape: status-rect")

# The box marker is contributed by the box brief plugin, while a retained version is
# decorated with the interpreter's leading star fragment.
add_test(NAME cli_box_brief_suffix
    COMMAND $<TARGET_FILE:Cli>
        "init; create box status 10 20 120 40 \"Ready\"; tree")
set_tests_properties(cli_box_brief_suffix PROPERTIES
    PASS_REGULAR_EXPRESSION "g#status \\(box\\)"
    FAIL_REGULAR_EXPRESSION "data-kind=box")

add_test(NAME cli_changed_brief_marker
    COMMAND $<TARGET_FILE:Cli>
        "init; create rect r 0 0 1 1; set r x 2; tree")
set_tests_properties(cli_changed_brief_marker PROPERTIES
    PASS_REGULAR_EXPRESSION "rect#r x=2 y=0 w=1 h=1 \\*")

add_test(NAME cli_star_text_after_save
    COMMAND $<TARGET_FILE:Cli>
        "init; create text t 0 0 \"T\"; save ${CMAKE_CURRENT_BINARY_DIR}/star_text.svg; set t content \"N\"; tree; undo; tree")
set_tests_properties(cli_star_text_after_save PROPERTIES
    PASS_REGULAR_EXPRESSION "text#t \\(0,0\\) text=\"N\" \\*"
    FAIL_REGULAR_EXPRESSION "text#t \\(0,0\\) text=\"T\" \\*")

set_tests_properties(cli_create_box PROPERTIES PASS_REGULAR_EXPRESSION
    "box#status created\nsvg \\(800 x 600 user units\\)\n.*g#status \\(box\\)\n.*rect#status-rect .*x=10 y=20 w=120 h=40 fill=#00ff00\n.*text#status-label .*text=\"Ready\"")
set_tests_properties(cli_box_marker PROPERTIES PASS_REGULAR_EXPRESSION
    "box#status  parent=svg\n  x=0 y=0 w=10 h=10\n  label=L\nsvg \\(800 x 600 user units\\)\n.*g#status \\(box\\)\n.*rect#status-rect .*x=0 y=0 w=10 h=10\n.*text#status-label .*text=\"L\"")

add_test(NAME cli_create_match
    COMMAND $<TARGET_FILE:Cli>
        "init; create match m 10 20; set m head-radius 2; set m body-length 5; show m; history")
set_tests_properties(cli_create_match PROPERTIES PASS_REGULAR_EXPRESSION
    "match#m created\nmatch#m updated: head-radius=2\nmatch#m updated: body-length=5\nmatch#m  parent=svg\n  head-radius=2\n  body-length=5\n  transform=translate\\(10 20\\)")

add_test(NAME cli_match_fixture
    COMMAND $<TARGET_FILE:Cli>
        "read ${CMAKE_SOURCE_DIR}/tests/fixtures/match.svg; show m; show m-head; set m body-length 6")
set_tests_properties(cli_match_fixture PROPERTIES PASS_REGULAR_EXPRESSION
    "match#m  parent=svg\n  head-radius=2\n  body-length=4\nerror: no such shape: m-head\nmatch#m updated: body-length=6")

add_test(NAME cli_match_roundtrip
    COMMAND $<TARGET_FILE:Cli>
        "init; create match m 10 20; set m head-radius 2; save ${CMAKE_CURRENT_BINARY_DIR}/cli_match.svg; read ${CMAKE_CURRENT_BINARY_DIR}/cli_match.svg; show m")
set_tests_properties(cli_match_roundtrip PROPERTIES PASS_REGULAR_EXPRESSION
    "saved to .*cli_match\\.svg \\(3 elements\\)\nread .*cli_match\\.svg \\(3 elements\\)\nmatch#m  parent=svg\n  head-radius=2\n  body-length=3")

# The unit systems are never mixed: an inch does not add up with a centimetre, and the
# answer says which of the two is which. WILL_FAIL cannot stand next to a pattern here -
# ctest inverts the pattern when it is set - and the exit code of a refused instruction is
# what the unknown-verb case below covers.
add_test(NAME cli_units
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 1cm 0 10mm 10mm; move r 1in 0 params restrict")
set_tests_properties(cli_units PROPERTIES PASS_REGULAR_EXPRESSION "1in is imperial and 1cm is metric")

# A canvas needs a positive size, and a shape dimension cannot be negative.
add_test(NAME cli_negative_init COMMAND $<TARGET_FILE:Cli> "init -5 -5")
set_tests_properties(cli_negative_init PROPERTIES PASS_REGULAR_EXPRESSION
    "error: canvas width must be positive")

add_test(NAME cli_zero_canvas COMMAND $<TARGET_FILE:Cli> "init; canvas 0")
set_tests_properties(cli_zero_canvas PROPERTIES PASS_REGULAR_EXPRESSION
    "error: canvas width must be positive")

add_test(NAME cli_negative_width
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 -1 1")
set_tests_properties(cli_negative_width PROPERTIES PASS_REGULAR_EXPRESSION
    "error: width must not be negative")

add_test(NAME cli_negative_set_width
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 1 1; set r width -1")
set_tests_properties(cli_negative_set_width PROPERTIES PASS_REGULAR_EXPRESSION
    "error: width must not be negative")

# A refused set leaves the tree untouched, including when it is saved and read back.
add_test(NAME cli_negative_set_width_not_saved
    COMMAND $<TARGET_FILE:Cli>
        "init; create rect a 0 0 10 10; set a width -7; save ${CMAKE_CURRENT_BINARY_DIR}/negative_set.svg; read ${CMAKE_CURRENT_BINARY_DIR}/negative_set.svg; show a")
set_tests_properties(cli_negative_set_width_not_saved PROPERTIES
    PASS_REGULAR_EXPRESSION "w=10 h=10"
    FAIL_REGULAR_EXPRESSION "w=-7")

add_test(NAME cli_nan_length COMMAND $<TARGET_FILE:Cli> "init; create rect nn nan 0 1 1")
set_tests_properties(cli_nan_length PROPERTIES PASS_REGULAR_EXPRESSION
    "cannot read 'nan' as a length")

add_test(NAME cli_scale_overflow
    COMMAND $<TARGET_FILE:Cli> "init; create rect huge 3e38 0 3e38 1; scale huge 2 params restrict; show huge")
set_tests_properties(cli_scale_overflow PROPERTIES
    PASS_REGULAR_EXPRESSION "error: \"scaled value\" must be a finite number"
    FAIL_REGULAR_EXPRESSION "x=inf|w=inf")

add_test(NAME cli_undo_after_init COMMAND $<TARGET_FILE:Cli> "init; undo")
set_tests_properties(cli_undo_after_init PROPERTIES PASS_REGULAR_EXPRESSION
    "error: undo not allowed after io command")

add_test(NAME cli_undo_after_save COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; save ${CMAKE_CURRENT_BINARY_DIR}/undo_after_save.svg; undo")
set_tests_properties(cli_undo_after_save PROPERTIES PASS_REGULAR_EXPRESSION
    "error: undo not allowed after io command")

add_test(NAME cli_undo_to_edit_baseline
    COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 1 1; undo; undo")
set_tests_properties(cli_undo_to_edit_baseline PROPERTIES PASS_REGULAR_EXPRESSION
    "error: undo not allowed after io command")

add_test(NAME cli_undo_after_canvas COMMAND $<TARGET_FILE:Cli> "init; canvas 1024 768; undo")
set_tests_properties(cli_undo_after_canvas PROPERTIES PASS_REGULAR_EXPRESSION
    "error: undo not allowed after io command")

add_test(NAME cli_undo_redo_history_outcome COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; move r 5 7; undo; redo")
set_tests_properties(cli_undo_redo_history_outcome PROPERTIES PASS_REGULAR_EXPRESSION
    "undo: rect#r moved by \\(5, 7\\) \\(HEAD 2\\)\nredo: rect#r moved by \\(5, 7\\) \\(HEAD 3\\)")

# `history` lists the current context branch, and `checkout` takes one of its ids.
add_test(NAME cli_history COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; move r 5 7; history")
set_tests_properties(cli_history PROPERTIES PASS_REGULAR_EXPRESSION
    "3 +rect#r moved by \\(5, 7\\) \\(HEAD\\)\n2 +rect#r created\n1 +baseline")

add_test(NAME cli_history_limit COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; move r 5 7; history 1")
set_tests_properties(cli_history_limit PROPERTIES
    PASS_REGULAR_EXPRESSION "3 +rect#r moved by \\(5, 7\\) \\(HEAD\\)\n2 +rect#r created\n1 +baseline")

add_test(NAME cli_zoom COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; zoom 2; history")
set_tests_properties(cli_zoom PROPERTIES
    PASS_REGULAR_EXPRESSION "zoom 2x\n2 +rect#r created \\(HEAD\\)\n1 +baseline")

add_test(NAME cli_zoom_invalid COMMAND $<TARGET_FILE:Cli> "zoom 0")
set_tests_properties(cli_zoom_invalid PROPERTIES PASS_REGULAR_EXPRESSION
    "error: zoom factor must be greater than zero")

add_test(NAME cli_history_head_after_undo COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; move r 5 7; undo; history")
set_tests_properties(cli_history_head_after_undo PROPERTIES
    PASS_REGULAR_EXPRESSION "3 +rect#r moved by \\(5, 7\\)\n2 +rect#r created \\(HEAD\\)\n1 +baseline"
    FAIL_REGULAR_EXPRESSION "3 +rect#r moved by \\(5, 7\\) \\(HEAD\\)")

add_test(NAME cli_history_after_canvas COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; canvas 800 600; history")
set_tests_properties(cli_history_after_canvas PROPERTIES PASS_REGULAR_EXPRESSION
    "3 +baseline \\(HEAD\\)")

# A save adds no hidden commit, and a one-chunk read creates its root in the real load
# commit. Context changes therefore continue the visible commit sequence without a gap.
add_test(NAME cli_context_commit_ids COMMAND $<TARGET_FILE:Cli>
    "init; create rect a 0 0 1 1; save ${CMAKE_CURRENT_BINARY_DIR}/context_ids.svg; create rect b 0 0 1 1; history; canvas 800 600; read ${CMAKE_CURRENT_BINARY_DIR}/context_ids.svg; history")
set_tests_properties(cli_context_commit_ids PROPERTIES PASS_REGULAR_EXPRESSION
    "5 +baseline \\(HEAD\\)")

add_test(NAME cli_history_baseline_head_after_undo COMMAND $<TARGET_FILE:Cli>
    "init; create rect a 0 0 1 1; canvas 800 600; create rect b 0 0 1 1; undo; history")
set_tests_properties(cli_history_baseline_head_after_undo PROPERTIES
    PASS_REGULAR_EXPRESSION "4 +rect#b created\n3 +baseline \\(HEAD\\)"
    FAIL_REGULAR_EXPRESSION "4 +rect#b created \\(HEAD\\)")

add_test(NAME cli_checkout COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; move r 5 7; checkout 2; show r; checkout 3; show r")
set_tests_properties(cli_checkout PROPERTIES PASS_REGULAR_EXPRESSION
    "checked out 2\n3 +rect#r moved by \\(5, 7\\)\n2 +rect#r created \\(HEAD\\)\n1 +baseline\nrect#r  parent=svg\n  x=0 y=0 w=1 h=1\nchecked out 3\n3 +rect#r moved by \\(5, 7\\) \\(HEAD\\)\n2 +rect#r created\n1 +baseline")

add_test(NAME cli_checkout_same_head COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; checkout 2; checkout 2")
set_tests_properties(cli_checkout_same_head PROPERTIES PASS_REGULAR_EXPRESSION
    "checked out 2 \\(no effect\\)\n2 +rect#r created \\(HEAD\\)\n1 +baseline")

add_test(NAME cli_checkout_limit COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; move r 5 7; checkout 1 1")
set_tests_properties(cli_checkout_limit PROPERTIES PASS_REGULAR_EXPRESSION
    "checked out 1\n3 +rect#r moved by \\(5, 7\\)\n2 +rect#r created\n1 +baseline \\(HEAD\\)")

add_test(NAME cli_checkout_unknown COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; checkout 999")
set_tests_properties(cli_checkout_unknown PROPERTIES PASS_REGULAR_EXPRESSION
    "error: no such commit: 999")

add_test(NAME cli_checkout_baseline COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; checkout 1; show r")
set_tests_properties(cli_checkout_baseline PROPERTIES PASS_REGULAR_EXPRESSION
    "checked out 1\n2 +rect#r created\n1 +baseline \\(HEAD\\)\nerror: no such shape: r")

# A parameter with a space is one word when it is quoted, and the answer prints it back
# the same way so the reader can copy it into another instruction.
add_test(NAME cli_invalid_quoted_id COMMAND $<TARGET_FILE:Cli> "init; create g \"a b\"")
set_tests_properties(cli_invalid_quoted_id PROPERTIES PASS_REGULAR_EXPRESSION
    "error: invalid XML id: \"a b\"")

add_test(NAME cli_quoted_id_error COMMAND $<TARGET_FILE:Cli> "init; delete \"id with space\"")
set_tests_properties(cli_quoted_id_error PROPERTIES PASS_REGULAR_EXPRESSION "error: no such shape: \"id with space\"")

add_test(NAME cli_quoted_attribute_error COMMAND $<TARGET_FILE:Cli> "init; create rect r 0 0 1 1; set r \"bad attr\" 1")
set_tests_properties(cli_quoted_attribute_error PROPERTIES PASS_REGULAR_EXPRESSION
    "error: plugin \"svg-editor\\.basic\": unknown attribute: \"bad attr\"")

add_test(NAME cli_show_class COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 0 0 1 1; set r class \"a b\"; show r")
set_tests_properties(cli_show_class PROPERTIES PASS_REGULAR_EXPRESSION "class=\"a b\"")

# `tree` and `show` list the fields in the order `save` writes them.
add_test(NAME cli_tree_attribute_order COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 1 2 3 4 red; set r class c; set r stroke blue; set r stroke-width 2; set r opacity 0.5; set r transform \"translate(5 6)\"; tree")
set_tests_properties(cli_tree_attribute_order PROPERTIES PASS_REGULAR_EXPRESSION
    "class=c x=1 y=2 w=3 h=4 fill=red stroke=blue stroke-width=2 opacity=0\\.5 transform=translate\\(5 6\\)")

add_test(NAME cli_show_attribute_order COMMAND $<TARGET_FILE:Cli>
    "init; create rect r 1 2 3 4 red; set r class c; set r stroke blue; set r stroke-width 2; set r opacity 0.5; set r transform \"translate(5 6)\"; show r")
set_tests_properties(cli_show_attribute_order PROPERTIES PASS_REGULAR_EXPRESSION
    "class=c\n  x=1 y=2 w=3 h=4\n  fill=red\n  stroke=blue\n  stroke-width=2\n  opacity=0\\.5\n  transform=translate\\(5 6\\)")

add_test(NAME cli_quoted_path COMMAND $<TARGET_FILE:Cli> "read \"no such file.svg\"")
set_tests_properties(cli_quoted_path PROPERTIES PASS_REGULAR_EXPRESSION "error: cannot read file: \"no such file.svg\"")

# A viewBox and the attributes of a text are editable and survive a save/read round trip.
add_test(NAME cli_set_view_box COMMAND $<TARGET_FILE:Cli>
    "init; set svg viewBox \"0 0 1024 768\"; show svg")
set_tests_properties(cli_set_view_box PROPERTIES PASS_REGULAR_EXPRESSION "viewBox=\"0 0 1024 768\"")

add_test(NAME cli_read_unsized_view_box COMMAND $<TARGET_FILE:Cli>
    "read ${CMAKE_SOURCE_DIR}/tests/fixtures/viewbox-only.svg; show svg")
set_tests_properties(cli_read_unsized_view_box PROPERTIES PASS_REGULAR_EXPRESSION
    "svg \\(unsized\\) viewBox=\"0 0 100 50\"")

add_test(NAME cli_read_partial_canvas COMMAND $<TARGET_FILE:Cli>
    "read ${CMAKE_SOURCE_DIR}/tests/fixtures/width-only.svg; show svg")
set_tests_properties(cli_read_partial_canvas PROPERTIES PASS_REGULAR_EXPRESSION
    "svg \\(300 user units x unset\\)")

add_test(NAME cli_invalid_view_box COMMAND $<TARGET_FILE:Cli>
    "init; set svg viewBox \"0 0 -1 10\"")
set_tests_properties(cli_invalid_view_box PROPERTIES PASS_REGULAR_EXPRESSION "cannot read .* as a viewBox")

add_test(NAME cli_set_text_style COMMAND $<TARGET_FILE:Cli>
    "init; create text t 20 40 \"hello\"; set t text-anchor middle; set t font-size 12pt; show t")
set_tests_properties(cli_set_text_style PROPERTIES PASS_REGULAR_EXPRESSION
    "text-anchor=middle font-size=12pt")

add_test(NAME cli_save_svg_attributes COMMAND $<TARGET_FILE:Cli>
    "init; set svg xmlns \"urn:example:svg\"; set svg viewBox \"0 0 100 50\"; create text t 1 2 \"hi\"; set t text-anchor end; set t font-size 8px; save ${CMAKE_CURRENT_BINARY_DIR}/cli_svg_attributes.svg; read ${CMAKE_CURRENT_BINARY_DIR}/cli_svg_attributes.svg; show svg")
set_tests_properties(cli_save_svg_attributes PROPERTIES PASS_REGULAR_EXPRESSION
    "svg xmlns=\"urn:example:svg\" \\(800 x 600 user units\\) viewBox=\"0 0 100 50\"")

# File input reports the ids it had to invent, and the tree is the loaded document.
add_test(NAME cli_read
    COMMAND $<TARGET_FILE:Cli> "read ${CMAKE_SOURCE_DIR}/tests/fixtures/load.svg; tree")
set_tests_properties(cli_read PROPERTIES PASS_REGULAR_EXPRESSION
    "warning: assigned id rect1 to unnamed <rect>")

add_test(NAME cli_read_count
    COMMAND $<TARGET_FILE:Cli> "read ${CMAKE_SOURCE_DIR}/tests/fixtures/load.svg")
set_tests_properties(cli_read_count PROPERTIES PASS_REGULAR_EXPRESSION
    "read .* \\(12 elements\\)")

add_test(NAME cli_read_tree
    COMMAND $<TARGET_FILE:Cli> "read ${CMAKE_SOURCE_DIR}/tests/fixtures/load.svg; tree")
set_tests_properties(cli_read_tree PROPERTIES PASS_REGULAR_EXPRESSION
    "rect#rect1 +x=1 y=2 w=30 h=40 fill=#3366ff")

# A save writes the current model tree, and reading it back preserves the named paints
# and the ids that the first read assigned.
add_test(NAME cli_save_roundtrip
    COMMAND $<TARGET_FILE:Cli>
        "read ${CMAKE_SOURCE_DIR}/tests/fixtures/load.svg; save ${CMAKE_CURRENT_BINARY_DIR}/cli_roundtrip.svg; read ${CMAKE_CURRENT_BINARY_DIR}/cli_roundtrip.svg; tree")
set_tests_properties(cli_save_roundtrip PROPERTIES PASS_REGULAR_EXPRESSION "fill=rebeccapurple")

add_test(NAME cli_save_count COMMAND $<TARGET_FILE:Cli>
    "init; create rect only 0 0 1 1; save ${CMAKE_CURRENT_BINARY_DIR}/cli_count.svg")
set_tests_properties(cli_save_count PROPERTIES PASS_REGULAR_EXPRESSION
    "saved to .*cli_count\\.svg \\(1 element\\)")

# A comment runs to the end of the line, including semicolons inside it.
add_test(NAME cli_comment COMMAND $<TARGET_FILE:Cli> "# a note; with an init that must not run")

# A create reports the element by the name a tree would print it by, and the parent by
# the same kind#id pair.
add_test(NAME cli_create_default COMMAND $<TARGET_FILE:Cli> "init; create g node1")
set_tests_properties(cli_create_default PROPERTIES PASS_REGULAR_EXPRESSION "g#node1 created")

add_test(NAME cli_create_result COMMAND $<TARGET_FILE:Cli>
    "init; create g node1; create text start-label 0 0 \"hello\" in node1")
set_tests_properties(cli_create_result PROPERTIES PASS_REGULAR_EXPRESSION
    "text#start-label created in g#node1")

add_test(NAME cli_help COMMAND $<TARGET_FILE:Cli> "help")
set_tests_properties(cli_help PROPERTIES PASS_REGULAR_EXPRESSION "create <kind> <id>|exit \\| quit")

# The automatically loaded stats DLL counts non-root SVG elements by kind. Character
# data stays part of its text element, and containers are reported separately.
add_test(NAME cli_stats
    COMMAND $<TARGET_FILE:Cli>
        "init; create g layer; create rect a 0 0 1 1 in layer; create rect b 0 0 1 1 in layer; create rect c 0 0 1 1; create circle d 0 0 1 in layer; create text t1 0 0 \"one\" in layer; create text t2 0 0 \"two\"; stats")
set_tests_properties(cli_stats PROPERTIES PASS_REGULAR_EXPRESSION
    "rect: 3  circle: 1  text: 2  \\(total 6, containers 1\\)")

add_test(NAME cli_stats_box
    COMMAND $<TARGET_FILE:Cli>
        "init; create box status 10 20 120 40 \"Ready\"; stats")
set_tests_properties(cli_stats_box PROPERTIES PASS_REGULAR_EXPRESSION
    "rect: 1  text: 1  \\(total 2, containers 1\\)")

add_test(NAME cli_stats_no_document COMMAND $<TARGET_FILE:Cli> "stats")
set_tests_properties(cli_stats_no_document PROPERTIES PASS_REGULAR_EXPRESSION
    "error: no document. use 'init' or 'read' first")

add_test(NAME cli_stats_operand COMMAND $<TARGET_FILE:Cli> "init; stats extra")
set_tests_properties(cli_stats_operand PROPERTIES PASS_REGULAR_EXPRESSION
    "error: plugin \"stats\": stats takes no operands")

add_test(NAME cli_plugin_help COMMAND $<TARGET_FILE:Cli> "help")
set_tests_properties(cli_plugin_help PROPERTIES PASS_REGULAR_EXPRESSION
    "stats[ ]+count elements by kind")

add_test(NAME cli_exit COMMAND $<TARGET_FILE:Cli>
    "init; create rect before 0 0 1 1; exit; create rect after 0 0 1 1; tree")
set_tests_properties(cli_exit PROPERTIES
    PASS_REGULAR_EXPRESSION "rect#before"
    FAIL_REGULAR_EXPRESSION "rect#after|rect#after created")

add_test(NAME cli_exit_operand COMMAND $<TARGET_FILE:Cli> "exit now")
set_tests_properties(cli_exit_operand PROPERTIES
    PASS_REGULAR_EXPRESSION "exit takes no operand")

set(DIR_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/dir-fixture")
set(DIR_EMPTY_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/dir-empty-fixture")
file(MAKE_DIRECTORY "${DIR_FIXTURE_DIR}/alpha" "${DIR_FIXTURE_DIR}/beta")
file(MAKE_DIRECTORY "${DIR_EMPTY_FIXTURE_DIR}")
file(WRITE "${DIR_FIXTURE_DIR}/.hidden" "")
file(WRITE "${DIR_FIXTURE_DIR}/alpha.svg" "")
file(WRITE "${DIR_FIXTURE_DIR}/zeta.svg" "")

# `dir` is a context command, but it is a read: it needs neither a document nor an
# IO baseline, and its direct entries are grouped and sorted independently of creation.
add_test(NAME cli_dir COMMAND $<TARGET_FILE:Cli> "dir")
set_tests_properties(cli_dir PROPERTIES
    WORKING_DIRECTORY "${DIR_FIXTURE_DIR}"
    PASS_REGULAR_EXPRESSION
        "\\[DIR\\]  alpha\n\\[DIR\\]  beta\n\\[FILE\\]  \\.hidden\n\\[FILE\\]  alpha\\.svg\n\\[FILE\\]  zeta\\.svg")

add_test(NAME cli_dir_empty COMMAND $<TARGET_FILE:Cli> "dir")
set_tests_properties(cli_dir_empty PROPERTIES
    WORKING_DIRECTORY "${DIR_EMPTY_FIXTURE_DIR}"
    PASS_REGULAR_EXPRESSION "\\(empty directory\\)")

add_test(NAME cli_dir_preserves_history
    COMMAND $<TARGET_FILE:Cli>
        "init; create rect r 0 0 1 1; dir; history; undo; redo")
set_tests_properties(cli_dir_preserves_history PROPERTIES
    WORKING_DIRECTORY "${DIR_FIXTURE_DIR}"
    PASS_REGULAR_EXPRESSION
        "2  rect#r created \\(HEAD\\)\n1  baseline\nundo: rect#r created \\(HEAD 1\\)\nredo: rect#r created \\(HEAD 2\\)")

# Configuration loading selects the same native modules by an ordered file instead of
# relying on automatic directory discovery. The full batch is validated before any
# command becomes available.
set(CLI_PLUGIN_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/cli-plugin-config")
file(MAKE_DIRECTORY "${CLI_PLUGIN_CONFIG_DIR}")
file(WRITE "${CLI_PLUGIN_CONFIG_DIR}/plugins.config.json"
    "{\"plugins\":[{\"module\":\"../../Ui/plugins/basic\"},{\"module\":\"../../Ui/plugins/stats\"},{\"module\":\"../../Ui/plugins/directory\"},{\"module\":\"../../Ui/plugins/box\",\"enabled\":false}]}")
file(WRITE "${CLI_PLUGIN_CONFIG_DIR}/rollback.config.json"
    "{\"plugins\":[{\"module\":\"../../Ui/plugins/basic\"},{\"module\":\"../../Ui/plugins/missing\"}]}")
file(WRITE "${CLI_PLUGIN_CONFIG_DIR}/invalid.config.json"
    "{\"plugins\":[")

add_test(NAME cli_config_plugins COMMAND $<TARGET_FILE:Cli>
    --config "${CLI_PLUGIN_CONFIG_DIR}/plugins.config.json"
    "init; create rect r 0 0 1 1; stats; dir")
set_tests_properties(cli_config_plugins PROPERTIES
    WORKING_DIRECTORY "${DIR_FIXTURE_DIR}"
    PASS_REGULAR_EXPRESSION
        "rect: 1  \\(total 1, containers 0\\);\\[DIR\\]  alpha")

add_test(NAME cli_config_disabled COMMAND $<TARGET_FILE:Cli>
    --config "${CLI_PLUGIN_CONFIG_DIR}/plugins.config.json"
    "init; create box b 0 0 1 1 \"disabled\"")
set_tests_properties(cli_config_disabled PROPERTIES PASS_REGULAR_EXPRESSION
    "error: unknown shape type: box")

add_test(NAME cli_config_rollback COMMAND $<TARGET_FILE:Cli>
    --config "${CLI_PLUGIN_CONFIG_DIR}/rollback.config.json"
    "init; create rect r 0 0 1 1")
set_tests_properties(cli_config_rollback PROPERTIES
    PASS_REGULAR_EXPRESSION
        "error: plugin not found: ../Ui/plugins/missing;error: plugin config rejected;error: unknown shape type: rect")

add_test(NAME cli_config_invalid COMMAND $<TARGET_FILE:Cli>
    --config "${CLI_PLUGIN_CONFIG_DIR}/invalid.config.json" "help")
set_tests_properties(cli_config_invalid PROPERTIES
    PASS_REGULAR_EXPRESSION
        "error: invalid plugin config: .*;error: expected")

add_test(NAME cli_unknown_verb COMMAND $<TARGET_FILE:Cli> "frobnicate")
set_tests_properties(cli_unknown_verb PROPERTIES WILL_FAIL TRUE)
