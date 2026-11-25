#include <array>
#include <cstdio>
#include <expected>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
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

bool has_warning(const std::vector<std::string>& warnings, std::string_view fragment) {
    for (const std::string& warning : warnings) {
        if (warning.find(fragment) != std::string::npos) return true;
    }
    return false;
}

std::optional<ProjectedEntity> project_nothing(Id, BackendSession&) {
    return std::nullopt;
}

std::expected<operation::ExtensionOperation, ir::Failure> parse_test(
    ParsedOperationView view) {
    return operation::ExtensionOperation{
        "test.thing", std::string{view.phrase},
        std::vector<std::string>{view.arguments.begin(), view.arguments.end()}};
}

std::expected<operation::ExtensionOperation, ir::Failure> parse_wrong_type(
    ParsedOperationView view) {
    return operation::ExtensionOperation{"wrong.type", std::string{view.phrase}, {}};
}

std::expected<operation::ExtensionOperation, ir::Failure> parse_throws(
    ParsedOperationView) {
    throw std::runtime_error("parse exploded");
}

PluginResult translate_test(const operation::ExtensionOperation&, BackendSession&) {
    ir::Report report;
    report.kind = ir::ResultKind::View;
    report.summary = "test operation";
    return PluginResult::reported(std::move(report));
}

PluginResult intercept_pass(const Intent&, BackendSession&, Id) {
    return PluginResult::pass();
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    DataPluginSet malformed;
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad", "bad", {}}, &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad.type", "", {}}, &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad",
        ir::TypeDescriptor{"bad.type", "bad",
                           {{"same", ir::ValueKind::Text},
                            {"same", ir::ValueKind::Integer}}},
        &project_nothing}));
    CHECK(!malformed.add(DataRegistration{
        "bad", ir::TypeDescriptor{"bad.type", "bad", {}}, nullptr}));
    CHECK(malformed.registrations().empty());
    CHECK(malformed.warnings().size() == 4);

    OperationPluginSet malformed_operations;
    CHECK(!malformed_operations.add(OperationRegistration{"plugin", "bad", std::nullopt,
                                                          nullptr}));
    CHECK(!malformed_operations.add(OperationRegistration{
        "plugin", "test.thing",
        ExtensionDeclaration{"test create", "help", &parse_test, nullptr}, nullptr}));
    CHECK(!malformed_operations.add(OperationRegistration{
        "plugin", "test.thing",
        ExtensionDeclaration{"test create", "", &parse_test, &translate_test}, nullptr}));
    CHECK(malformed_operations.registrations().empty());

    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{document, planner};

    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "plugin-a", ir::TypeDescriptor{"test.thing", "thing",
                                      {{"label", ir::ValueKind::Text}}},
        &project_nothing}));
    DataPluginSet duplicate_data;
    CHECK(duplicate_data.add(DataRegistration{
        "plugin-b", ir::TypeDescriptor{"test.thing", "other", {}}, &project_nothing}));
    interpreter.merge(data, "a.dll");
    interpreter.merge(duplicate_data, "b.dll");
    CHECK(has_warning(interpreter.warnings(), "duplicate frontend type 'test.thing'"));
    CHECK(interpreter.has_type("test.thing"));

    OperationPluginSet operations;
    CHECK(operations.add(OperationRegistration{
        "plugin-a", "test.thing",
        ExtensionDeclaration{"test short", "short help", &parse_test, &translate_test},
        &intercept_pass}));
    interpreter.merge(operations, "a.dll");
    CHECK(interpreter.has_operation_phrase("test short"));
    CHECK(interpreter.help().find("test short") != std::string::npos);

    // No phrase match means the core grammar remains responsible.
    CHECK(!interpreter.parse_operation(std::array<std::string, 2>{"test", "other"})
               .has_value());

    const std::vector<std::string> short_words{"test", "short", "argument"};
    const auto short_parsed = interpreter.parse_operation(short_words);
    CHECK(short_parsed.has_value());
    CHECK(short_parsed.has_value() && short_parsed->has_value());
    if (short_parsed.has_value() && short_parsed->has_value()) {
        const auto* extension =
            std::get_if<operation::ExtensionOperation>(&**short_parsed);
        CHECK(extension != nullptr);
        if (extension != nullptr) {
            CHECK(extension->type == "test.thing");
            CHECK(extension->arguments.size() == 1);
        }
        const Result result = interpreter.dispatch(**short_parsed);
        CHECK(result.ok());
        if (const auto* report = std::get_if<ir::Report>(&result.result)) {
            CHECK(report->summary == "test operation");
        }
    }

    // A longer exact prefix wins over the shorter one registered first.
    OperationPluginSet longer;
    CHECK(longer.add(OperationRegistration{
        "plugin-a", "test.thing",
        ExtensionDeclaration{"test short long", "long help", &parse_test, &translate_test},
        nullptr}));
    interpreter.merge(longer, "long.dll");
    const std::vector<std::string> long_words{"test", "short", "long"};
    const auto long_parsed = interpreter.parse_operation(long_words);
    CHECK(long_parsed.has_value());
    if (long_parsed.has_value() && long_parsed->has_value()) {
        const auto* extension = std::get_if<operation::ExtensionOperation>(&**long_parsed);
        CHECK(extension != nullptr);
        if (extension != nullptr) CHECK(extension->name == "test short long");
    }

    OperationPluginSet duplicate_operation;
    CHECK(duplicate_operation.add(OperationRegistration{
        "plugin-b", "test.thing",
        ExtensionDeclaration{"test short", "duplicate", &parse_test, &translate_test},
        nullptr}));
    interpreter.merge(duplicate_operation, "c.dll");
    CHECK(has_warning(interpreter.warnings(), "duplicate operation registration"));

    OperationPluginSet wrong_type;
    CHECK(wrong_type.add(OperationRegistration{
        "plugin-a", "test.thing",
        ExtensionDeclaration{"test wrong", "wrong", &parse_wrong_type, &translate_test},
        nullptr}));
    interpreter.merge(wrong_type, "wrong.dll");
    const std::vector<std::string> wrong_words{"test", "wrong"};
    const auto wrong = interpreter.parse_operation(wrong_words);
    CHECK(wrong.has_value() && !wrong->has_value());
    if (wrong.has_value() && !wrong->has_value()) {
        CHECK(wrong->error().code == "bad-operation");
    }

    OperationPluginSet throwing;
    CHECK(throwing.add(OperationRegistration{
        "plugin-a", "test.thing",
        ExtensionDeclaration{"test throw", "throw", &parse_throws, &translate_test}, nullptr}));
    interpreter.merge(throwing, "throw.dll");
    const std::vector<std::string> throw_words{"test", "throw"};
    const auto thrown = interpreter.parse_operation(throw_words);
    CHECK(thrown.has_value() && !thrown->has_value());
    if (thrown.has_value() && !thrown->has_value()) {
        CHECK(thrown->error().code == "parse");
    }

    OperationPluginSet unknown_type;
    CHECK(unknown_type.add(OperationRegistration{
        "plugin-a", "missing.type",
        ExtensionDeclaration{"test missing", "missing", &parse_test, &translate_test},
        nullptr}));
    interpreter.merge(unknown_type, "missing.dll");
    CHECK(has_warning(interpreter.warnings(), "unregistered type"));
    CHECK(!interpreter.has_operation_phrase("test missing"));

    return failures == 0 ? 0 : 1;
}
