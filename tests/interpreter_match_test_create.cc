#include "interpreter_match_test_shared.hh"

namespace match_test {

void check_create(MatchFixture& fixture) {
    fixture.plugins.load(SVG_EDITOR_MATCH_PLUGIN_DIR);
    CHECK(fixture.interpreter.has_type("svg-editor.match"));
    CHECK(fixture.plugins.has_command("create match"));
    CHECK(dispatch(fixture.interpreter, ir::Init{}).ok());
    const std::size_t before = fixture.document.position();
    CHECK(create_match(fixture.plugins,
                       {"create", "match", "m", "10", "20"})
              .ok());
    CHECK(fixture.document.position() == before + 1);
    CHECK(fixture.document.element_count() == 3);
    CHECK(fixture.document.find("m").has_value());
    CHECK(fixture.document.find("m-head").has_value());
    CHECK(fixture.document.find("m-body").has_value());

    const auto head = raw_circle(fixture.document, "m-head");
    CHECK(head && length_value(head->cx) == 0.0F &&
          length_value(head->cy) == 0.0F && length_value(head->r) == 1.0F);
    const auto head_node = raw_node(fixture.document, "m-head");
    CHECK(head_node &&
          is_named(head_node->paint_attr.fill, Color::NamedColorId::Red));
    const auto body = raw_rect(fixture.document, "m-body");
    CHECK(body && length_value(body->x) == -0.5F &&
          length_value(body->y) == -3.0F &&
          length_value(body->w) == 1.0F &&
          length_value(body->h) == 3.0F);
    const auto body_node = raw_node(fixture.document, "m-body");
    CHECK(body_node &&
          is_named(body_node->paint_attr.fill, Color::NamedColorId::Yellow));

    const ir::TreeView tree = fixture.interpreter.tree();
    CHECK(tree.rows.size() == 4);
    const ir::Entity* entity = row(tree, "m");
    CHECK(entity != nullptr);
    if (entity) {
        CHECK(entity->type == "svg:g");
        CHECK(entity->display_name == "g");
    }
    const auto virtual_match = fixture.interpreter.entity("m");
    CHECK(virtual_match.has_value());
    if (!virtual_match) return;
    CHECK(virtual_match->type == "svg-editor.match");
    CHECK(virtual_match->display_name == "match");
    const ir::Property* radius = property(*virtual_match, "head-radius");
    const ir::Property* length = property(*virtual_match, "body-length");
    CHECK(radius != nullptr && length != nullptr);
    if (radius) {
        CHECK(length_value(std::get<LengthPercentage>(radius->value)) == 1.0F);
    }
    if (length) {
        CHECK(length_value(std::get<LengthPercentage>(length->value)) == 3.0F);
    }
}

}  // namespace match_test
