#include "interpreter_match_test_shared.hh"

namespace match_test {

namespace {

void check_head_radius_value(Document& document) {
    const auto head = raw_circle(document, "m-head");
    CHECK(head.has_value());
    if (head) CHECK(length_value(head->r) == 2.0F);
}

void check_body_size(Document& document) {
    const auto body = raw_rect(document, "m-body");
    CHECK(body.has_value());
    if (!body) return;
    CHECK(length_value(body->y) == -5.0F);
    CHECK(length_value(body->h) == 5.0F);
}

void check_resize_properties(MatchFixture& fixture) {
    const Result radius = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "head-radius", "2"});
    CHECK(radius.ok());
    CHECK(report_summary(radius) == "match#m updated: head-radius=2");
    check_head_radius_value(fixture.document);
    const Result length = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "body-length", "5"});
    CHECK(length.ok());
    CHECK(report_summary(length) == "match#m updated: body-length=5");
    check_body_size(fixture.document);
}

void check_style(MatchFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("m"), "class",
                                   "enemy active"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("m"), "opacity",
                                   "0.5"})
              .ok());
    const auto group = raw_node(fixture.document, "m");
    CHECK(group.has_value());
    CHECK(group->identity_attr.class_ == "enemy active");
    CHECK(group->paint_attr.opacity == 0.5F);
}

void check_refusals(MatchFixture& fixture) {
    const Result zero = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "head-radius", "0"});
    CHECK(!zero.ok());
    CHECK(has_code(zero, "invalid-size"));
    const Result bad = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "body-length", "wide"});
    CHECK(!bad.ok());
    CHECK(has_code(bad, "invalid-size"));
    const Result unsupported = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "colour", "red"});
    CHECK(!unsupported.ok());
    CHECK(has_code(unsupported, "unsupported-property"));
}

void check_rgb(const Color::RGB* rgb) {
    CHECK(rgb != nullptr);
    if (rgb == nullptr) return;
    CHECK(rgb->r == 255);
    CHECK(rgb->g >= 245);
    CHECK(rgb->b >= 240);
}

void check_temperature(MatchFixture& fixture) {
    const Result hot = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "temperature", "6500"});
    CHECK(hot.ok());
    CHECK(report_summary(hot) == "match#m updated: temperature=6500");
    const auto head = raw_node(fixture.document, "m-head");
    const Color* color = head ? color_of(head->paint_attr.fill) : nullptr;
    const auto* rgb =
        color == nullptr ? nullptr : std::get_if<Color::RGB>(&color->specific);
    check_rgb(rgb);
    const Result cold = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "temperature", "999"});
    CHECK(!cold.ok());
    CHECK(has_code(cold, "invalid-temperature"));
}

void check_style_and_refusals(MatchFixture& fixture) {
    check_style(fixture);
    check_refusals(fixture);
    check_temperature(fixture);
}

}  // namespace

void check_properties(MatchFixture& fixture) {
    const Result hidden = dispatch(fixture.interpreter, ir::Show{"m-head"});
    CHECK(!hidden.ok() && has_code(hidden, "missing-entity"));
    check_resize_properties(fixture);
    check_style_and_refusals(fixture);
    const Result moved = dispatch(
        fixture.interpreter,
        ir::Move{ir::EntityRef::named("m"),
                 Length{3.0F, Length::Unit::UserUnit},
                 Length{4.0F, Length::Unit::UserUnit}});
    CHECK(moved.ok());
    CHECK(report_summary(moved).find("match#m moved by") !=
          std::string::npos);
    const Result scaled =
        dispatch(fixture.interpreter, ir::ScaleBy{ir::EntityRef::named("m"), 2.0F});
    CHECK(scaled.ok());
    CHECK(report_summary(scaled).find("match#m scaled by 2") !=
          std::string::npos);
}

}  // namespace match_test
