#include "interpreter_box_test_shared.hh"

namespace box_test {

namespace {

void check_children(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::CreateNode{"note", "svg:rect",
                                  ir::EntityRef::named("status"), true})
              .ok());
    CHECK(fixture.interpreter.tree().rows.size() == 5);
    CHECK(dispatch(fixture.interpreter, ir::Undo{}).ok());
    CHECK(fixture.interpreter.tree().rows.size() == 4);
    CHECK(dispatch(fixture.interpreter, ir::Redo{}).ok());
}

void check_attach_and_group(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::CreateNode{"detached", "svg:rect"})
              .ok());
    const Result attached = dispatch(
        fixture.interpreter,
        ir::AddTo{ir::EntityRef::named("status"),
                  ir::EntityRef::named("detached")});
    CHECK(attached.ok());
    CHECK(report_summary(attached).find("detached added to box#status") !=
          std::string::npos);
    CHECK(dispatch(fixture.interpreter,
                   ir::AddTo{ir::EntityRef::root(),
                             ir::EntityRef::named("detached")})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::Group{"pair",
                             {ir::EntityRef::named("status"),
                              ir::EntityRef::named("detached")}})
              .ok());
    const Result hidden = dispatch(
        fixture.interpreter,
        ir::Group{"leak", {ir::EntityRef::named("status-rect"),
                           ir::EntityRef::named("detached")}});
    CHECK(!hidden.ok());
    CHECK(has_code(hidden, "missing-entity"));
}

void check_delete_and_order(BoxFixture& fixture) {
    CHECK(dispatch(fixture.interpreter,
                   ir::AddTo{ir::EntityRef::root(),
                             ir::EntityRef::named("status")})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::Delete{ir::EntityRef::named("pair")})
              .ok());
    CHECK(row(fixture.interpreter.tree(), "status") != nullptr);
    CHECK(row(fixture.interpreter.tree(), "detached") == nullptr);
    CHECK(create_box(fixture.plugins,
                     {"create", "box", "doomed", "0", "0", "1", "1",
                      "Doomed"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::Delete{ir::EntityRef::named("doomed")})
              .ok());
    CHECK(!fixture.document.find("doomed").has_value());
    CHECK(!fixture.document.find("doomed-rect").has_value());
    CHECK(!fixture.document.find("doomed-label").has_value());
    CHECK(dispatch(fixture.interpreter,
                   ir::CreateNode{"other", "svg:g"})
              .ok());
    CHECK(dispatch(fixture.interpreter,
                   ir::Front{ir::EntityRef::named("status")})
              .ok());
    const std::vector<Id> front =
        child_ids(fixture.document, fixture.document.root());
    CHECK(!front.empty());
    CHECK(dispatch(fixture.interpreter,
                   ir::Back{ir::EntityRef::named("status")})
              .ok());
    const std::vector<Id> back =
        child_ids(fixture.document, fixture.document.root());
    CHECK(!back.empty());
    CHECK(dispatch(fixture.interpreter,
                   ir::Delete{ir::EntityRef::named("other")})
              .ok());
}

}  // namespace

void check_structure(BoxFixture& fixture) {
    check_children(fixture);
    check_attach_and_group(fixture);
    check_delete_and_order(fixture);
}

}  // namespace box_test
