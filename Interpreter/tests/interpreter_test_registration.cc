#include "interpreter_test_shared.hh"

namespace interpreter_test {

namespace {

void check_successful_directory() {
    Document document;
    Editor editor{document};
    FakeDirectoryReader reader{DirectoryView{
        "C:/work",
        {{"docs", DirectoryEntryKind::Directory},
         {"demo.svg", DirectoryEntryKind::File},
         {"broken", DirectoryEntryKind::Other}}}};
    FileSystem files{document, reader};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    const ir::Result result = interpreter.dispatch(ir::ListDirectory{});
    CHECK(result.ok());
    const auto* view = std::get_if<ir::View>(&result.result);
    const auto* directory =
        view == nullptr ? nullptr : std::get_if<ir::DirectoryView>(view);
    CHECK(directory != nullptr);
    if (directory != nullptr) {
        CHECK(directory->path == "C:/work");
        CHECK(directory->entries.size() == 3);
    }
}

void check_failed_directory() {
    Document document;
    Editor editor{document};
    FakeDirectoryReader failed_reader{
        std::unexpected(std::string{"C:/denied"})};
    FileSystem failed_files{document, failed_reader};
    Planner failed_planner{document, editor, failed_files};
    Interpreter failed{failed_planner};
    const ir::Result failure = failed.dispatch(ir::ListDirectory{});
    CHECK(!failure.ok());
    const auto* value = std::get_if<ir::Failure>(&failure.result);
    CHECK(value != nullptr &&
          value->message == "cannot read directory: C:/denied");
}

}  // namespace

void check_directory() {
    check_successful_directory();
    check_failed_directory();
}

void check_registration() {
    DataPluginSet malformed;
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad", "bad", "bad", {}},
        DataKind::parse("thing"), &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad.type", "svg:g", "", {}},
        DataKind::parse("thing"), &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad",
        ir::TypeDescriptor{"bad.type", "svg:g", "bad",
                           {{"same", ir::ValueKind::Text},
                            {"same", ir::ValueKind::Integer}}},
        DataKind::parse("thing"), &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad.type", "svg:g", "bad", {}},
        DataKind::parse("thing"), nullptr}));
    CHECK(malformed.registrations().empty());
    CHECK(malformed.warnings().size() == 4);

    OperationPluginSet operations;
    CHECK(!operations.add(OperationRegistration{"plugin", "bad", {}}));
    CHECK(!operations.add(OperationRegistration{
        "plugin", "test.thing",
        {{ir::OperationKind::CreateNode, &handle}}}));
    CHECK(!operations.add(OperationRegistration{
        "plugin", "test.thing", {{ir::OperationKind::Move, nullptr}}}));
    CHECK(!operations.add(OperationRegistration{
        "plugin", "test.thing",
        {{ir::OperationKind::Move, &handle},
         {ir::OperationKind::Move, &handle}}}));
    CHECK(operations.registrations().empty());

    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "plugin-a", ir::TypeDescriptor{"test.thing", "svg:g", "thing", {}},
        DataKind::parse("thing"), &project_nothing}));
    interpreter.merge(data, "a.dll");
    CHECK(interpreter.has_type("test.thing"));
    DataPluginSet duplicate;
    CHECK(duplicate.add(DataRegistration{
        "plugin-b", ir::TypeDescriptor{"test.thing", "svg:g", "other", {}},
        DataKind::parse("other"), &project_nothing}));
    interpreter.merge(duplicate, "b.dll");
    CHECK(has_warning(interpreter.warnings(),
                      "duplicate frontend type 'test.thing'"));

    OperationPluginSet handlers;
    CHECK(handlers.add(OperationRegistration{
        "plugin-a", "test.thing", {{ir::OperationKind::Move, &handle}}}));
    interpreter.merge(handlers, "a.dll");
    CHECK(interpreter.has_operation_handler("test.thing",
                                            ir::OperationKind::Move));
    CHECK(!interpreter.has_operation_handler("test.thing",
                                             ir::OperationKind::Delete));
    OperationPluginSet duplicate_handler;
    CHECK(duplicate_handler.add(OperationRegistration{
        "plugin-b", "test.thing", {{ir::OperationKind::Move, &handle}}}));
    interpreter.merge(duplicate_handler, "c.dll");
    CHECK(has_warning(interpreter.warnings(), "duplicate operation handler"));
    OperationPluginSet unknown;
    CHECK(unknown.add(OperationRegistration{
        "plugin-a", "missing.type", {{ir::OperationKind::Move, &handle}}}));
    interpreter.merge(unknown, "missing.dll");
    CHECK(has_warning(interpreter.warnings(), "unregistered type"));

    DataPluginSet selectors;
    CHECK(selectors.add(DataRegistration{
        "test.left", ir::TypeDescriptor{"test.left", "svg:g", "left", {}},
        DataKind::parse("shared"), &project_left}));
    CHECK(!selectors.add(DataRegistration{
        "test.right", ir::TypeDescriptor{"test.right", "svg:g", "right", {}},
        DataKind::parse("shared"), &project_right}));
}

}  // namespace interpreter_test
