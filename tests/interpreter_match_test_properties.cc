#include "interpreter_match_test_shared.hh"

namespace match_test {

namespace {

void check_resize_properties(MatchFixture& fixture) {
    const Result radius = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "head-radius", "2"});
    CHECK(radius.ok());
    CHECK(report_summary(radius) == "match#m updated: head-radius=2");
    const auto head = raw_circle(fixture.document, "m-head");
    CHECK(head && length_value(head->r) == 2.0F);
    const Result length = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "body-length", "5"});
    CHECK(length.ok());
    CHECK(report_summary(length) == "match#m updated: body-length=5");
    const auto body = raw_rect(fixture.document, "m-body");
    CHECK(body && length_value(body->y) == -5.0F &&
          length_value(body->h) == 5.0F);
}

void check_style_and_refusals(MatchFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("m"), "class",
                                   "enemy active"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::SetProperty{ir::EntityRef::named("m"), "opacity",
                                   "0.5"})
              .ok());
    const auto group = raw_node(fixture.document, "m");
    CHECK(group && group->identity_attr.class_ == "enemy active" &&
          group->paint_attr.opacity == 0.5F);
    const Result zero = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "head-radius", "0"});
    CHECK(!zero.ok() && has_code(zero, "invalid-size"));
    const Result bad = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "body-length", "wide"});
    CHECK(!bad.ok() && has_code(bad, "invalid-size"));
    const Result unsupported = dispatch(
        fixture.interpreter,
        ir::SetProperty{ir::EntityRef::named("m"), "colour", "red"});
    CHECK(!unsupported.ok() && has_code(unsupported, "unsupported-property"));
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
