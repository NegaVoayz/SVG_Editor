set(PLUGIN_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/plugins")
file(MAKE_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
file(WRITE "${PLUGIN_FIXTURE_DIR}/badload.dll" "this is not a DLL")

add_library(PluginFixtureFirst MODULE Fixture.cc)
set_target_properties(PluginFixtureFirst PROPERTIES
    PREFIX ""
    OUTPUT_NAME "a_fixture"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
target_compile_definitions(PluginFixtureFirst PRIVATE FIXTURE_SECOND=0)
target_link_libraries(PluginFixtureFirst PRIVATE SvgEditor::PluginApi SvgEditor::Warnings)

add_library(PluginFixtureSecond MODULE Fixture.cc)
set_target_properties(PluginFixtureSecond PROPERTIES
    PREFIX ""
    OUTPUT_NAME "b_fixture"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
target_compile_definitions(PluginFixtureSecond PRIVATE FIXTURE_SECOND=1)
target_link_libraries(PluginFixtureSecond PRIVATE SvgEditor::PluginApi SvgEditor::Warnings)

add_library(PluginFixtureBadAbi MODULE BadAbi.cc)
set_target_properties(PluginFixtureBadAbi PROPERTIES
    PREFIX ""
    OUTPUT_NAME "bad_abi"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
target_link_libraries(PluginFixtureBadAbi PRIVATE SvgEditor::PluginApi SvgEditor::Warnings)

add_executable(plugin_runtime_test plugin_runtime_test.cc)
target_compile_definitions(plugin_runtime_test PRIVATE
    SVG_EDITOR_PLUGIN_TEST_DIR="${PLUGIN_FIXTURE_DIR}")
target_link_libraries(plugin_runtime_test PRIVATE
    SvgEditor::Plugin
    SvgEditor::Planner
    SvgEditor::Warnings)
add_dependencies(plugin_runtime_test
    PluginFixtureFirst
    PluginFixtureSecond
    PluginFixtureBadAbi)
add_test(NAME plugin_runtime COMMAND plugin_runtime_test)
