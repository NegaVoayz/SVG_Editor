set(PLUGIN_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/plugins")
file(MAKE_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
file(WRITE "${PLUGIN_FIXTURE_DIR}/badload.dll" "this is not a DLL")
file(WRITE "${PLUGIN_FIXTURE_DIR}/config-enabled.json"
    "{\"plugins\":[{\"module\":\"a_commands\"},{\"module\":\"b_commands\",\"enabled\":false},{\"module\":\"c_data\",\"options\":{\"ignored\":true}}]}")
file(WRITE "${PLUGIN_FIXTURE_DIR}/config-rollback.json"
    "{\"plugins\":[{\"module\":\"a_commands\"},{\"module\":\"missing\"}]}")
file(WRITE "${PLUGIN_FIXTURE_DIR}/config-invalid.json"
    "{\"plugins\":[")
file(WRITE "${PLUGIN_FIXTURE_DIR}/config-manifest.json"
    "{\"plugins\":[{\"module\":\"manifest_mismatch\"}]}")

function(add_plugin_fixture target output commands second data operations bad type_id)
    add_library(${target} MODULE Fixture.cc FixtureColor.cc)
    set_target_properties(${target} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${output}"
        RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
    target_compile_definitions(${target} PRIVATE
        FIXTURE_COMMANDS=${commands}
        FIXTURE_SECOND=${second}
        FIXTURE_DATA=${data}
        FIXTURE_OPERATIONS=${operations}
        FIXTURE_BAD_REGISTRATION=${bad}
        FIXTURE_LATE_COMMAND_FAILURE=0
        FIXTURE_TYPE="${type_id}")
    target_link_libraries(${target} PRIVATE SvgEditor::PluginApi SvgEditor::Warnings)
endfunction()

# Loaded in filename order. The first command module establishes the duplicate command's
# value; the second proves first-wins. One module contributes only commands, one only data,
# one only operations, and one all three halves through independent entry points.
add_plugin_fixture(PluginFixtureCommands a_commands 1 0 0 0 0 "fixture.type")

add_plugin_fixture(PluginFixtureCommandsSecond b_commands 1 1 0 0 0 "fixture.type")

add_plugin_fixture(PluginFixtureData c_data 0 0 1 0 0 "fixture.type")

add_plugin_fixture(PluginFixtureOperations d_operations 0 0 0 1 0 "fixture.type")

add_plugin_fixture(PluginFixtureBoth e_both 1 0 1 1 0 "fixture.type")

add_plugin_fixture(PluginFixtureBadRegistration f_bad_registration 0 0 0 0 1 "fixture.type")

add_plugin_fixture(PluginFixtureSelectorConflict h_selector_conflict 0 0 1 0 0
    "fixture.second")

add_library(PluginFixtureLateCommand MODULE Fixture.cc FixtureColor.cc)
set_target_properties(PluginFixtureLateCommand PROPERTIES
    PREFIX ""
    OUTPUT_NAME "i_late_command"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
target_compile_definitions(PluginFixtureLateCommand PRIVATE
    FIXTURE_COMMANDS=1
    FIXTURE_SECOND=0
    FIXTURE_DATA=0
    FIXTURE_OPERATIONS=0
    FIXTURE_BAD_REGISTRATION=0
    FIXTURE_LATE_COMMAND_FAILURE=1
    FIXTURE_TYPE="fixture.late")
target_link_libraries(PluginFixtureLateCommand PRIVATE
    SvgEditor::PluginApi SvgEditor::Warnings)

add_library(PluginFixtureBadAbi MODULE BadAbi.cc)
set_target_properties(PluginFixtureBadAbi PROPERTIES
    PREFIX ""
    OUTPUT_NAME "g_bad_abi"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
target_link_libraries(PluginFixtureBadAbi PRIVATE SvgEditor::PluginApi SvgEditor::Warnings)

add_library(PluginFixtureManifestMismatch MODULE ManifestMismatch.cc)
set_target_properties(PluginFixtureManifestMismatch PROPERTIES
    PREFIX ""
    OUTPUT_NAME "manifest_mismatch"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_FIXTURE_DIR}")
target_link_libraries(PluginFixtureManifestMismatch PRIVATE
    SvgEditor::PluginApi SvgEditor::Warnings)

add_executable(plugin_runtime_test plugin_runtime_test.cc)
target_compile_definitions(plugin_runtime_test PRIVATE
    SVG_EDITOR_PLUGIN_TEST_DIR="${PLUGIN_FIXTURE_DIR}"
    SVG_EDITOR_PLUGIN_CONFIG_ENABLED="${PLUGIN_FIXTURE_DIR}/config-enabled.json"
    SVG_EDITOR_PLUGIN_CONFIG_ROLLBACK="${PLUGIN_FIXTURE_DIR}/config-rollback.json"
    SVG_EDITOR_PLUGIN_CONFIG_INVALID="${PLUGIN_FIXTURE_DIR}/config-invalid.json"
    SVG_EDITOR_PLUGIN_CONFIG_MANIFEST="${PLUGIN_FIXTURE_DIR}/config-manifest.json")
target_link_libraries(plugin_runtime_test PRIVATE
    SvgEditor::Plugin
    SvgEditor::Planner
    SvgEditor::Warnings)
add_dependencies(plugin_runtime_test
    PluginFixtureCommands
    PluginFixtureCommandsSecond
    PluginFixtureData
    PluginFixtureOperations
    PluginFixtureBoth
    PluginFixtureBadRegistration
    PluginFixtureSelectorConflict
    PluginFixtureLateCommand
    PluginFixtureBadAbi
    PluginFixtureManifestMismatch
    SvgEditorBasicPlugin)
add_custom_command(TARGET plugin_runtime_test POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:SvgEditorBasicPlugin>" "${PLUGIN_FIXTURE_DIR}")
add_test(NAME plugin_runtime COMMAND plugin_runtime_test)
