#include "flow_test_shared.hh"

#include <type_traits>
#include <variant>
#include <vector>

namespace {

using namespace flow_test;

void check_fresh_change(Fixture& fixture) {
    const ir::Result fresh = fixture.interpreter.query(
        ir::HasChanged{ir::EntityRef::named("base")});
    CHECK(fresh.ok());
    const auto* fresh_view = std::get_if<ir::View>(&fresh.result);
    const auto* fresh_change =
        fresh_view == nullptr ? nullptr : std::get_if<ir::ChangeView>(fresh_view);
    CHECK(fresh_change != nullptr);
    if (fresh_change != nullptr) {
        CHECK(!fresh_change->changed);
        CHECK(fresh_change->node.id == "base");
    }
}

void check_changed_change(Fixture& fixture, std::size_t before) {
    CHECK(fixture.interpreter.dispatch(
              ir::SetProperty{ir::EntityRef::named("base"), "x", "1"}).ok());
    const ir::Result changed = fixture.interpreter.query(
        ir::HasChanged{ir::EntityRef::named("base")});
    CHECK(changed.ok());
    const auto* changed_view = std::get_if<ir::View>(&changed.result);
    const auto* changed_node = changed_view == nullptr
                                   ? nullptr
                                   : std::get_if<ir::ChangeView>(changed_view);
    CHECK(changed_node != nullptr && changed_node->changed);
    CHECK(fixture.document.depth() == before + 1);
}

void check_read_change(Fixture& fixture) {
    const CommandResult read = invoke(
        fixture.interpreter, UserCommandHandler{UserReadFn{&read_change}},
        {"readchange"});
    const auto& result = std::get<ir::Result>(read);
    CHECK(result.ok());
    const auto* view = std::get_if<ir::View>(&result.result);
    const auto* change =
        view == nullptr ? nullptr : std::get_if<ir::ChangeView>(view);
    CHECK(change != nullptr && change->changed);
}

void check_change_queries(Fixture& fixture) {
    CHECK(fixture.interpreter.dispatch(ir::Init{}).ok());
    CHECK(fixture.interpreter.dispatch(
              ir::CreateNode{"base", "svg:rect"}).ok());
    const std::size_t before = fixture.document.depth();
    check_fresh_change(fixture);
    check_changed_change(fixture, before);
    check_read_change(fixture);
}

void register_virtual_type(Fixture& fixture) {
    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "test.flow", ir::TypeDescriptor{"test.flow", "svg:g", "flow", {}},
        DataKind::parse("flow"), &project_flow}));
    fixture.interpreter.merge(data, "flow-test");
    CHECK(fixture.interpreter.dispatch(
              ir::CreateNode{"virtual-base", "svg:g"}).ok());
    CHECK(fixture.planner.dispatch(SetModelKind{
              NodeRef{SvgIdRef{"virtual-base"}}, *DataKind::parse("flow")}).ok());

    BriefPluginSet briefs;
    CHECK(briefs.add(BriefRegistration{
        "test.empty", "test.flow", &empty_brief}));
    CHECK(briefs.add(BriefRegistration{
        "test.decorated", "test.flow", &decorated_brief}));
    fixture.interpreter.merge(briefs, "flow-test");
    OperationPluginSet operations;
    CHECK(operations.add(OperationRegistration{
        "test.flow", "test.flow", {{ir::OperationKind::Move, &move_flow}}}));
    fixture.interpreter.merge(operations, "flow-test");
}

void check_virtual_brief(Fixture& fixture) {
    const ir::Result decorated = fixture.interpreter.query(
        ir::Brief{ir::EntityRef::named("virtual-base")});
    CHECK(decorated.ok());
    const auto* view = std::get_if<ir::View>(&decorated.result);
    const auto* brief =
        view == nullptr ? nullptr : std::get_if<ir::BriefView>(view);
    CHECK(brief != nullptr);
    if (brief != nullptr) {
        CHECK(brief->text.ends_with(" (decorated)"));
        CHECK(brief->text.find("  ") == std::string::npos);
    }
}

void check_virtual_operations(Fixture& fixture) {
    const std::size_t before = fixture.document.depth();
    const ir::Result moved = fixture.interpreter.dispatch(
        ir::Move{ir::EntityRef::named("virtual-base"), units(5.0F),
                 units(7.0F)});
    CHECK(moved.ok());
    CHECK(fixture.document.depth() == before + 1);
    const ir::Result missing = fixture.interpreter.dispatch(
        ir::Delete{ir::EntityRef::named("virtual-base")});
    CHECK(!missing.ok());
    const auto* error = std::get_if<ir::Failure>(&missing.result);
    CHECK(error != nullptr && error->code == "unsupported-operation");
}

void check_virtual_type(Fixture& fixture) {
    check_virtual_brief(fixture);
    check_virtual_operations(fixture);
}

void check_read_and_write_flows(Fixture& fixture) {
    const CommandResult read = invoke(
        fixture.interpreter, UserCommandHandler{UserReadFn{&bad_read}},
        {"badread"});
    CHECK(!std::get<ir::Result>(read).ok());
    CHECK(!fixture.document.find("forbidden").has_value());

    const std::size_t before_write = fixture.document.depth();
    const CommandResult wrote = invoke(
        fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write"});
    CHECK(std::get<ir::Result>(wrote).ok());
    CHECK(fixture.document.depth() == before_write + 1);
    CHECK(fixture.document.find("branch-five").has_value());

    CHECK(fixture.interpreter.dispatch(
              ir::CreateNode{"paint", "svg:rect"}).ok());
    CHECK(fixture.interpreter.dispatch(ir::SetProperty{
              ir::EntityRef::named("paint"), "fill", "green"}).ok());
    const std::size_t before_say = fixture.document.depth();
    const CommandResult said = invoke(
        fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"say", "paint"});
    CHECK(std::get<ir::Result>(said).ok());
    CHECK(fixture.document.depth() == before_say + 1);
    CHECK(fixture.document.find("paint-color").has_value());
}

void check_rollback_failures(Fixture& fixture) {
    const std::size_t before_rollback = fixture.document.depth();
    const CommandResult rolled_back = invoke(
        fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write", "rollback"});
    CHECK(!std::get<ir::Result>(rolled_back).ok());
    CHECK(fixture.document.depth() == before_rollback);
    CHECK(!fixture.document.find("temporary").has_value());

    const std::size_t before_poison = fixture.document.depth();
    const CommandResult poisoned = invoke(
        fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write", "poison"});
    CHECK(!std::get<ir::Result>(poisoned).ok());
    CHECK(fixture.document.depth() == before_poison);
    CHECK(!fixture.document.find("must-not-commit").has_value());

    const std::size_t before_intent_rst = fixture.document.depth();
    intent_rst_observed = false;
    const CommandResult rst = invoke(
        fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write", "intent-rst"});
    CHECK(!std::get<ir::Result>(rst).ok());
    CHECK(intent_rst_observed);
    CHECK(fixture.document.depth() == before_intent_rst);
}

void check_nested_and_exception_failures(Fixture& fixture) {
    for (const std::string name : {"nested-file", "nested-history"}) {
        const CommandResult nested = invoke(
            fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
            {"write", name});
        CHECK(!std::get<ir::Result>(nested).ok());
    }
    const CommandResult thrown = invoke(
        fixture.interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write", "exception"});
    CHECK(!std::get<ir::Result>(thrown).ok());
    CHECK(!fixture.document.find("temporary").has_value());
}

void check_one_shot(Fixture& fixture) {
    const std::size_t before = fixture.document.position();
    const CommandResult undone = invoke(
        fixture.interpreter, UserCommandHandler{UserOneShotFn{&one_shot}},
        {"one"});
    CHECK(std::get<ir::Result>(undone).ok());
    CHECK(fixture.document.position() != before);
}

}  // namespace

int main() {
    Fixture fixture;
    check_change_queries(fixture);
    register_virtual_type(fixture);
    check_virtual_type(fixture);
    check_read_and_write_flows(fixture);
    check_rollback_failures(fixture);
    check_nested_and_exception_failures(fixture);
    check_one_shot(fixture);
    return failures == 0 ? 0 : 1;
}
