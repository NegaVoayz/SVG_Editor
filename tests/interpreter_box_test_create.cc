#include "interpreter_box_test_shared.hh"

namespace box_test {

namespace {

bool unchanged(const Result& result) {
    const auto* view = std::get_if<ir::View>(&result.result);
    const auto* change =
        view == nullptr ? nullptr : std::get_if<ir::ChangeView>(view);
    return change != nullptr && !change->changed;
}

const Container* container_of(const std::optional<SVGNode>& group) {
    return group ? std::get_if<Container>(&group->data) : nullptr;
}

const Container::Group* group_specific(const Container* container) {
    return container ? std::get_if<Container::Group>(&container->specific)
                     : nullptr;
}

std::string group_kind_of(Document& document, std::string_view id) {
    const std::optional<SVGNode> group = raw_node(document, id);
    const Container::Group* specific = group_specific(container_of(group));
    return specific == nullptr ? std::string{} : specific->data_kind;
}

void check_status_entity(const ir::TreeView& tree) {
    const ir::Entity* entity = row(tree, "status");
    CHECK(entity != nullptr);
    if (entity) {
        CHECK(entity->type == "svg:g");
        CHECK(entity->display_name == "g");
    }
}

void check_status_anchor(const ir::TreeView& tree) {
    const ir::TreeRow* anchor = tree_row(tree, "status");
    CHECK(anchor != nullptr);
    if (anchor) {
        CHECK(anchor->brief.find("data-kind") == std::string::npos);
        CHECK(anchor->brief.ends_with(" (box)"));
    }
}

void check_virtual_box(Interpreter& interpreter) {
    const std::optional<ir::Entity> virtual_box = interpreter.entity("status");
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

}  // namespace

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

    CHECK(unchanged(dispatch(
        fixture.interpreter, ir::HasChanged{ir::EntityRef::named("status")})));
    CHECK(group_kind_of(fixture.document, "status") == "box");

    const ir::TreeView tree = fixture.interpreter.tree();
    CHECK(tree.rows.size() == 4);
    check_status_entity(tree);
    check_status_anchor(tree);
    CHECK(row(tree, "status-rect") != nullptr);
    CHECK(row(tree, "status-label") != nullptr);

    check_virtual_box(fixture.interpreter);
}

}  // namespace box_test
