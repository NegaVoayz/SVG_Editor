#include "interpreter_match_test_shared.hh"

namespace match_test {

void check_structure_and_persistence(MatchFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::CreateNode{"extra", "svg:rect",
                                  ir::EntityRef::named("m"), true})
              .ok());
    CHECK(row(fixture.interpreter.tree(), "extra") != nullptr);
    CHECK(dispatch(fixture.interpreter, ir::Undo{}).ok());
    CHECK(row(fixture.interpreter.tree(), "extra") == nullptr);
    CHECK(dispatch(fixture.interpreter, ir::Redo{}).ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::CreateNode{"c-head", "svg:rect"})
              .ok());
    const Result refused = create_match(
        fixture.plugins, {"create", "match", "c", "1", "2", "in", "m"});
    CHECK(!refused.ok());
    CHECK(!fixture.document.find("c").has_value());
    CHECK(fixture.document.find("c-head").has_value());

    CHECK(dispatch(fixture.interpreter,
                   ir::Save{std::string{SVG_EDITOR_MATCH_TEST_FILE}})
              .ok());
    CHECK(std::filesystem::exists(SVG_EDITOR_MATCH_TEST_FILE));
    CHECK(dispatch(fixture.interpreter,
                   ir::Read{std::string{SVG_EDITOR_MATCH_TEST_FILE}})
              .ok());
    const ir::TreeView loaded = fixture.interpreter.tree();
    CHECK(row(loaded, "m") != nullptr);
    CHECK(row(loaded, "m-head") != nullptr);
    CHECK(row(loaded, "m-body") != nullptr);
    CHECK(row(loaded, "extra") != nullptr);

    Interpreter restarted{fixture.planner};
    plugin::PluginRuntime plugins{
        restarted, std::span<const std::string_view>{}};
    plugins.load(SVG_EDITOR_MATCH_PLUGIN_DIR);
    const ir::Entity* entity = row(restarted.tree(), "m");
    CHECK(entity != nullptr);
    if (entity) CHECK(entity->type == "svg:g");
    const auto virtual_match = restarted.entity("m");
    CHECK(virtual_match.has_value());
    if (virtual_match) CHECK(virtual_match->type == "svg-editor.match");
}

}  // namespace match_test
