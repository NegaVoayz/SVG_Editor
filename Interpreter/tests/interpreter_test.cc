#include <cstdio>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Interpreter.hh"
#include "Planner.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::interpreter;

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

bool has_warning(const std::vector<std::string>& warnings,
                 std::string_view fragment) {
    for (const std::string& warning : warnings) {
        if (warning.find(fragment) != std::string::npos) return true;
    }
    return false;
}

std::optional<ProjectedEntity> project_nothing(
    ir::EntityRef, ReadIntentFlow&) {
    return std::nullopt;
}

ir::Result handle(ir::OperationKind, const ir::Operation&,
                  const TargetContext&, IntentFlow&) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.summary = "test operation";
    return Result{ir::ResultKind::Change, std::move(report)};
}

class FakeDirectoryReader final : public DirectoryReader {
public:
    explicit FakeDirectoryReader(std::expected<DirectoryView, std::string> value)
        : value_(std::move(value)) {}

    std::expected<DirectoryView, std::string> read_current() override {
        return value_;
    }

private:
    std::expected<DirectoryView, std::string> value_;
};

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    Document directory_document;
    Editor directory_editor{directory_document};
    FakeDirectoryReader directory_reader{DirectoryView{
        "C:/work",
        {{"docs", DirectoryEntryKind::Directory},
         {"demo.svg", DirectoryEntryKind::File},
         {"broken", DirectoryEntryKind::Other}}}};
    FileSystem directory_files{directory_document, directory_reader};
    Planner directory_planner{directory_document, directory_editor,
                               directory_files};
    Interpreter directory_interpreter{directory_document, directory_planner};
    const ir::Result directory = directory_interpreter.dispatch(ir::ListDirectory{});
    CHECK(directory.ok());
    CHECK(directory.kind == ir::ResultKind::View);
    const auto* directory_value = std::get_if<ir::View>(&directory.result);
    const auto* directory_view =
        directory_value == nullptr ? nullptr
                                   : std::get_if<ir::DirectoryView>(directory_value);
    CHECK(directory_view != nullptr);
    if (directory_view != nullptr) {
        CHECK(directory_view->path == "C:/work");
        CHECK(directory_view->entries.size() == 3);
        CHECK(directory_view->entries[0].kind == ir::DirectoryKind::Directory);
        CHECK(directory_view->entries[1].kind == ir::DirectoryKind::File);
        CHECK(directory_view->entries[2].kind == ir::DirectoryKind::Other);
    }

    Document failed_directory_document;
    Editor failed_directory_editor{failed_directory_document};
    FakeDirectoryReader failed_reader{std::unexpected(std::string{"C:/denied"})};
    FileSystem failed_directory_files{failed_directory_document, failed_reader};
    Planner failed_directory_planner{failed_directory_document,
                                      failed_directory_editor,
                                      failed_directory_files};
    Interpreter failed_directory_interpreter{failed_directory_document,
                                              failed_directory_planner};
    const ir::Result failed_directory =
        failed_directory_interpreter.dispatch(ir::ListDirectory{});
    CHECK(!failed_directory.ok());
    const auto* failure = std::get_if<ir::Failure>(&failed_directory.result);
    CHECK(failure != nullptr && failure->message ==
                                   "cannot read directory: C:/denied");
    CHECK(failed_directory_interpreter.dispatch(ir::Init{}).ok());

    DataPluginSet malformed;
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad", "bad", "bad", {}},
        &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad.type", "bad.type", "", {}},
        &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad",
        ir::TypeDescriptor{"bad.type", "bad.type", "bad",
                           {{"same", ir::ValueKind::Text},
                            {"same", ir::ValueKind::Integer}}},
        &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad.type", "bad.type", "bad", {}},
        nullptr}));
    CHECK(malformed.registrations().empty());
    CHECK(malformed.warnings().size() == 4);

    OperationPluginSet malformed_operations;
    CHECK(!malformed_operations.add(OperationRegistration{
        "plugin", "bad", {}}));
    CHECK(!malformed_operations.add(OperationRegistration{
        "plugin", "test.thing",
        {{ir::OperationKind::CreateNode, &handle}}}));
    CHECK(!malformed_operations.add(OperationRegistration{
        "plugin", "test.thing",
        {{ir::OperationKind::Move, nullptr}}}));
    CHECK(!malformed_operations.add(OperationRegistration{
        "plugin", "test.thing",
        {{ir::OperationKind::Move, &handle},
         {ir::OperationKind::Move, &handle}}}));
    CHECK(malformed_operations.registrations().empty());

    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{document, planner};

    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "plugin-a",
        ir::TypeDescriptor{"test.thing", "test.thing", "thing", {}},
        &project_nothing}));
    interpreter.merge(data, "a.dll");
    CHECK(interpreter.has_type("test.thing"));

    DataPluginSet duplicate_data;
    CHECK(duplicate_data.add(DataRegistration{
        "plugin-b",
        ir::TypeDescriptor{"test.thing", "test.thing", "other", {}},
        &project_nothing}));
    interpreter.merge(duplicate_data, "b.dll");
    CHECK(has_warning(interpreter.warnings(),
                      "duplicate frontend type 'test.thing'"));

    OperationPluginSet operations;
    CHECK(operations.add(OperationRegistration{
        "plugin-a", "test.thing",
        {{ir::OperationKind::Move, &handle}}}));
    interpreter.merge(operations, "a.dll");
    CHECK(interpreter.has_operation_handler(
        "test.thing", ir::OperationKind::Move));
    CHECK(!interpreter.has_operation_handler(
        "test.thing", ir::OperationKind::Delete));

    OperationPluginSet duplicate_operation;
    CHECK(duplicate_operation.add(OperationRegistration{
        "plugin-b", "test.thing",
        {{ir::OperationKind::Move, &handle}}}));
    interpreter.merge(duplicate_operation, "c.dll");
    CHECK(has_warning(interpreter.warnings(),
                      "duplicate operation handler"));

    OperationPluginSet unknown_type;
    CHECK(unknown_type.add(OperationRegistration{
        "plugin-a", "missing.type",
        {{ir::OperationKind::Move, &handle}}}));
    interpreter.merge(unknown_type, "missing.dll");
    CHECK(has_warning(interpreter.warnings(), "unregistered type"));

    return failures == 0 ? 0 : 1;
}
