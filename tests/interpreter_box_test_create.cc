#include "interpreter_box_test_shared.hh"

namespace box_test {

void check_create(BoxFixture& fixture) {
    fixture.plugins.load(SVG_EDITOR_BOX_PLUGIN_DIR);
    CHECK(fixture.interpreter.has_type("svg-editor.box"));
    CHECK(fixture.plugins.has_command("create box"));
    CHECK(dispatch(fixture.interpreter, ir::Init{}).ok());
    const std::size_t before = fixture.document.position();
    CHECK(create_box(fixture.plugins,
                     {"create", "box", "status", "10", "20", "120", "40",
                      "Ready", "#00ff00"})
              .ok());
    CHECK(fixture.document.position() == before + 1);
    CHECK(fixture.document.element_count() == 3);
    CHECK(fixture.document.find("status").has_value());
    CHECK(fixture.document.find("status-rect").has_value());
    CHECK(fixture.document.find("status-label").has_value());

    const Result fresh = dispatch(
        fixture.interpreter, ir::HasChanged{ir::EntityRef::named("status")});
    const auto* view = std::get_if<ir::View>(&fresh.result);
    const auto* change =
        view == nullptr ? nullptr : std::get_if<ir::ChangeView>(view);
    CHECK(change != nullptr && !change->changed);
    const std::optional<SVGNode> group = raw_node(fixture.document, "status");
    CHECK(group.has_value());
    if (group) {
        const auto* container = std::get_if<Container>(&group->data);
        CHECK(container != nullptr);
        if (container) {
            const auto* specific =
                std::get_if<Container::Group>(&container->specific);
            CHECK(specific != nullptr && specific->data_kind == "box");
        }
    }

    const ir::TreeView tree = fixture.interpreter.tree();
    CHECK(tree.rows.size() == 4);
    const ir::Entity* entity = row(tree, "status");
    CHECK(entity != nullptr);
    if (entity) {
        CHECK(entity->type == "svg:g");
        CHECK(entity->display_name == "g");
    }
    const ir::TreeRow* anchor = tree_row(tree, "status");
    CHECK(anchor != nullptr);
    if (anchor) {
        CHECK(anchor->brief.find("data-kind") == std::string::npos);
        CHECK(anchor->brief.ends_with(" (box)"));
    }
    CHECK(row(tree, "status-rect") != nullptr);
    CHECK(row(tree, "status-label") != nullptr);

    const std::optional<ir::Entity> virtual_box =
        fixture.interpreter.entity("status");
    CHECK(virtual_box.has_value());
    if (virtual_box) {
        CHECK(virtual_box->type == "svg-editor.box");
        CHECK(virtual_box->display_name == "box");
        CHECK(property(*virtual_box, "x") != nullptr);
        CHECK(property(*virtual_box, "w") != nullptr);
        CHECK(property(*virtual_box, "label") != nullptr);
        CHECK(property(*virtual_box, "fill") != nullptr);
    }
}

}  // namespace box_test
