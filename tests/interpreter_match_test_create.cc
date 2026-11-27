#include "interpreter_match_test_shared.hh"

namespace match_test {

namespace {

void check_head_geometry(const std::optional<Shape::Circle>& head) {
    CHECK(head.has_value());
    if (!head) return;
    CHECK(length_value(head->cx) == 0.0F);
    CHECK(length_value(head->cy) == 0.0F);
    CHECK(length_value(head->r) == 1.0F);
}

void check_head_fill(const std::optional<SVGNode>& node) {
    CHECK(node.has_value());
    if (!node) return;
    CHECK(is_named(node->paint_attr.fill, Color::NamedColorId::Red));
}

void check_body_geometry(const std::optional<Shape::Rect>& body) {
    CHECK(body.has_value());
    if (!body) return;
    CHECK(length_value(body->x) == -0.5F);
    CHECK(length_value(body->y) == -3.0F);
    CHECK(length_value(body->w) == 1.0F);
    CHECK(length_value(body->h) == 3.0F);
}

void check_body_fill(const std::optional<SVGNode>& node) {
    CHECK(node.has_value());
    if (!node) return;
    CHECK(is_named(node->paint_attr.fill, Color::NamedColorId::Yellow));
}

void check_match_entity(const ir::TreeView& tree) {
    const ir::Entity* entity = row(tree, "m");
    CHECK(entity != nullptr);
    if (entity) {
        CHECK(entity->type == "svg:g");
        CHECK(entity->display_name == "g");
    }
}

void check_head_radius(const std::optional<ir::Entity>& entity) {
    const ir::Property* radius = entity ? property(*entity, "head-radius") : nullptr;
    CHECK(radius != nullptr);
    if (radius == nullptr) return;
    CHECK(length_value(std::get<LengthPercentage>(radius->value)) == 1.0F);
}

void check_body_length(const std::optional<ir::Entity>& entity) {
    const ir::Property* length = entity ? property(*entity, "body-length") : nullptr;
    CHECK(length != nullptr);
    if (length == nullptr) return;
    CHECK(length_value(std::get<LengthPercentage>(length->value)) == 3.0F);
}

void check_virtual_match(Interpreter& interpreter) {
    const auto virtual_match = interpreter.entity("m");
    CHECK(virtual_match.has_value());
    if (!virtual_match) return;
    CHECK(virtual_match->type == "svg-editor.match");
    CHECK(virtual_match->display_name == "match");
    check_head_radius(virtual_match);
    check_body_length(virtual_match);
}

}  // namespace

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

    check_head_geometry(raw_circle(fixture.document, "m-head"));
    check_head_fill(raw_node(fixture.document, "m-head"));
    check_body_geometry(raw_rect(fixture.document, "m-body"));
    check_body_fill(raw_node(fixture.document, "m-body"));

    const ir::TreeView tree = fixture.interpreter.tree();
    CHECK(tree.rows.size() == 4);
    check_match_entity(tree);
    check_virtual_match(fixture.interpreter);
}

}  // namespace match_test
