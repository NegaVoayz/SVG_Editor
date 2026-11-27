#include "interpreter_box_test_shared.hh"

namespace box_test {

namespace {

void check_hidden_entities(BoxFixture& fixture) {
    const Result hidden =
        dispatch(fixture.interpreter, ir::Show{"status-rect"});
    CHECK(!hidden.ok());
    CHECK(has_code(hidden, "missing-entity"));
    CHECK(!dispatch(fixture.interpreter,
                    ir::ReadProperty{ir::PropertyRef{"status-rect", "x"}})
               .ok());
    CHECK(!dispatch(fixture.interpreter,
                    ir::WriteProperty{ir::PropertyRef{"status-rect", "x"},
                                      user_length(1.0F)})
               .ok());
}

void check_geometry_and_labels(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "x", "55"})
              .ok());
    const auto moved = raw_rect(fixture.document, "status-rect");
    CHECK(moved && length_value(moved->x) == 55.0F);
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "content",
                                   "Changed"})
              .ok());
    const auto changed = fixture.interpreter.entity("status");
    CHECK(changed.has_value());
    if (changed) {
        const ir::Property* label = property(*changed, "label");
        CHECK(label != nullptr);
        if (label) CHECK(std::get<std::string>(label->value) == "Changed");
    }
    CHECK(raw_text(fixture.document, "status-label") == "Changed");
}

void check_sizes_and_motion(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "width",
                                   "140"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "height",
                                   "70"})
              .ok());
    const auto rect = raw_rect(fixture.document, "status-rect");
    CHECK(rect && length_value(rect->w) == 140.0F &&
          length_value(rect->h) == 70.0F);
    const Result moved = dispatch(
        fixture.interpreter,
        ir::Move{ir::EntityRef::named("status"), user_length(3.0F),
                 user_length(4.0F)});
    CHECK(moved.ok());
    CHECK(report_summary(moved).find("box#status moved by") !=
          std::string::npos);
    const Result scaled = dispatch(
        fixture.interpreter,
        ir::ScaleBy{ir::EntityRef::named("status"), 2.0F});
    CHECK(scaled.ok());
    CHECK(report_summary(scaled).find("box#status scaled by 2") !=
          std::string::npos);
}

void check_paint_and_style(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "fill",
                                   "#0000ff"})
              .ok());
    const auto group = raw_node(fixture.document, "status");
    const auto rect = raw_node(fixture.document, "status-rect");
    CHECK(group && is_rgb(group->paint_attr.fill, 0, 0, 255));
    CHECK(rect && is_rgb(rect->paint_attr.fill, 0, 0, 255));
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "class",
                                   "boxed"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "opacity",
                                   "0.75"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("status"), "transform",
                                   "translate(9 11)"})
              .ok());
    const auto styled = raw_node(fixture.document, "status");
    CHECK(styled.has_value());
    if (!styled) return;
    CHECK(styled->identity_attr.class_ == "boxed");
    CHECK(styled->paint_attr.opacity == 0.75F);
    CHECK(length_value(styled->transform_attr.transform.e) == 9.0F);
    CHECK(length_value(styled->transform_attr.transform.f) == 11.0F);
}

void check_refusals(BoxFixture& fixture) {
    const Result unsupported = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("status"), "cx", "1"});
    CHECK(!unsupported.ok());
    const auto* failure = std::get_if<ir::Failure>(&unsupported.result);
    CHECK(failure != nullptr && failure->plugin == "svg-editor.box" &&
          failure->code == "unsupported-property");
    const Result ungroup = dispatch(
        fixture.interpreter, ir::Ungroup{ir::EntityRef::named("status")});
    CHECK(!ungroup.ok());
    CHECK(has_code(ungroup, "unsupported-operation"));
}

}  // namespace

void check_properties(BoxFixture& fixture) {
    check_hidden_entities(fixture);
    check_geometry_and_labels(fixture);
    check_sizes_and_motion(fixture);
    check_paint_and_style(fixture);
    check_refusals(fixture);
}

}  // namespace box_test
