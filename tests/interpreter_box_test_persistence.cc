#include "interpreter_box_test_shared.hh"

namespace box_test {

void check_persistence(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::Save{std::string{SVG_EDITOR_BOX_TEST_FILE}})
              .ok());
    CHECK(std::filesystem::exists(SVG_EDITOR_BOX_TEST_FILE));
    CHECK(dispatch(fixture.interpreter,
                   ir::Read{std::string{SVG_EDITOR_BOX_TEST_FILE}})
              .ok());
    const ir::TreeView loaded = fixture.interpreter.tree();
    CHECK(row(loaded, "status") != nullptr);
    CHECK(row(loaded, "status-rect") != nullptr);
    CHECK(row(loaded, "status-label") != nullptr);
    CHECK(row(loaded, "note") != nullptr);
    CHECK(fixture.document.element_count() == 4);

    Interpreter restarted{fixture.planner};
    plugin::PluginRuntime plugins{
        restarted, std::span<const std::string_view>{}};
    plugins.load(SVG_EDITOR_BOX_PLUGIN_DIR);
    const ir::TreeView tree = restarted.tree();
    const ir::Entity* entity = row(tree, "status");
    CHECK(entity != nullptr);
    if (entity) CHECK(entity->type == "svg:g");
    const std::optional<ir::Entity> virtual_box = restarted.entity("status");
    CHECK(virtual_box.has_value());
    if (virtual_box) CHECK(virtual_box->type == "svg-editor.box");
}

}  // namespace box_test
