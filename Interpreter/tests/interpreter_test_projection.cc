#include "interpreter_test_shared.hh"

namespace interpreter_test {

namespace {

void check_invalid_projection(std::string type, std::string data_kind,
                              ProjectFunction project, std::string_view code) {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "test.invalid", ir::TypeDescriptor{type, "svg:g", "invalid", {}},
        DataKind::parse(data_kind), project}));
    interpreter.merge(data, "invalid-test");
    CHECK(interpreter.dispatch(ir::Init{}).ok());
    CHECK(create_marked(planner, "invalid", data_kind));
    const Result result =
        interpreter.dispatch(ir::Show{ir::EntityRef::named("invalid")});
    CHECK(!result.ok());
    const auto* failure = std::get_if<ir::Failure>(&result.result);
    CHECK(failure != nullptr && failure->code == code);
}

}  // namespace

void check_selection() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    CHECK(interpreter.dispatch(ir::Init{}).ok());
    CHECK(create_marked(planner, "left", "left"));
    CHECK(create_marked(planner, "right", "right"));
    CHECK(create_marked(planner, "unknown", "no-registration"));

    DataPluginSet selectors;
    CHECK(selectors.add(DataRegistration{
        "test.right", ir::TypeDescriptor{"test.right", "svg:g", "right", {}},
        DataKind::parse("right"), &project_right}));
    CHECK(selectors.add(DataRegistration{
        "test.noise", ir::TypeDescriptor{"test.noise", "svg:g", "noise", {}},
        DataKind::parse("noise"), &project_noise}));
    CHECK(selectors.add(DataRegistration{
        "test.left", ir::TypeDescriptor{"test.left", "svg:g", "left", {}},
        DataKind::parse("left"), &project_left}));
    interpreter.merge(selectors, "selector-test");
    OperationPluginSet operations;
    CHECK(operations.add(OperationRegistration{
        "test.left", "test.left",
        {{ir::OperationKind::SetProperty, &set_class}}}));
    interpreter.merge(operations, "selector-test");
    projection_counts = {};
    const auto left = interpreter.entity("left");
    const auto right = interpreter.entity("right");
    const auto unknown = interpreter.entity("unknown");
    CHECK(left.has_value());
    CHECK(left->type == "test.left");
    CHECK(right.has_value());
    CHECK(right->type == "test.right");
    CHECK(unknown.has_value());
    CHECK(unknown->type == "svg:g");
    CHECK(projection_counts.left == 1);
    CHECK(projection_counts.right == 1);
    CHECK(projection_counts.noise == 0);

    const std::vector<std::string> words{"read-twice"};
    const CommandResult twice = interpreter.invoke_command(
        UserCommandHandler{UserReadFn{&show_left_twice}},
        ParsedCommandView{words});
    CHECK(std::holds_alternative<Result>(twice));
    if (std::holds_alternative<Result>(twice)) CHECK(std::get<Result>(twice).ok());
    CHECK(projection_counts.left == 1);
    CHECK(interpreter.dispatch(ir::SetProperty{
              ir::EntityRef::named("left"), "class", "changed"}).ok());
    static_cast<void>(interpreter.entity("left"));
    CHECK(projection_counts.left == 2);
}

void check_projection_failures() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "test.broken", ir::TypeDescriptor{"test.broken", "svg:g", "broken", {}},
        DataKind::parse("broken"), &project_broken}));
    interpreter.merge(data, "broken-test");
    CHECK(interpreter.dispatch(ir::Init{}).ok());
    CHECK(create_marked(planner, "failing", "broken"));
    const Result result =
        interpreter.dispatch(ir::Show{ir::EntityRef::named("failing")});
    CHECK(!result.ok());
    const auto* failure = std::get_if<ir::Failure>(&result.result);
    CHECK(failure != nullptr && failure->code == "projection-failure" &&
          failure->plugin == "test.broken");
    check_invalid_projection("test.wrong-id", "wrong-id", &project_wrong_id,
                             "projection-id");
    check_invalid_projection("test.wrong-hidden", "wrong-hidden",
                             &project_wrong_hidden, "projection-hidden");
}

}  // namespace interpreter_test
