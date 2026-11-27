#pragma once

#include <cstdio>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Interpreter.hh"
#include "Planner.hh"

namespace interpreter_test {

using namespace svg_editor;
using namespace svg_editor::interpreter;

inline int failures = 0;

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

inline bool has_warning(const std::vector<std::string>& warnings,
                        std::string_view fragment) {
    for (const std::string& warning : warnings) {
        if (warning.find(fragment) != std::string::npos) return true;
    }
    return false;
}

inline std::expected<ProjectedEntity, ir::Failure> project_nothing(
    ir::EntityRef node, ReadIntentFlow&) {
    ir::Entity entity;
    entity.id = node.id;
    entity.type = "test.thing";
    entity.display_name = "thing";
    return ProjectedEntity{std::move(entity), {}};
}

struct ProjectionCounts {
    int left = 0;
    int right = 0;
    int noise = 0;
};

inline ProjectionCounts projection_counts;

inline std::expected<ProjectedEntity, ir::Failure> project_left(
    ir::EntityRef node, ReadIntentFlow&) {
    ++projection_counts.left;
    ir::Entity entity;
    entity.id = node.id;
    entity.type = "test.left";
    entity.display_name = "left";
    return ProjectedEntity{std::move(entity), {}};
}

inline std::expected<ProjectedEntity, ir::Failure> project_right(
    ir::EntityRef node, ReadIntentFlow&) {
    ++projection_counts.right;
    ir::Entity entity;
    entity.id = node.id;
    entity.type = "test.right";
    entity.display_name = "right";
    return ProjectedEntity{std::move(entity), {}};
}

inline std::expected<ProjectedEntity, ir::Failure> project_noise(
    ir::EntityRef node, ReadIntentFlow&) {
    ++projection_counts.noise;
    ir::Entity entity;
    entity.id = node.id;
    entity.type = "test.noise";
    entity.display_name = "noise";
    return ProjectedEntity{std::move(entity), {}};
}

inline std::expected<ProjectedEntity, ir::Failure> project_broken(
    ir::EntityRef, ReadIntentFlow&) {
    return std::unexpected(ir::Failure{
        "test.broken", "projection-failure", "the selected projector failed"});
}

inline std::expected<ProjectedEntity, ir::Failure> project_wrong_id(
    ir::EntityRef, ReadIntentFlow&) {
    ir::Entity entity;
    entity.id = "wrong-id";
    entity.type = "test.wrong-id";
    entity.display_name = "wrong";
    return ProjectedEntity{std::move(entity), {}};
}

inline std::expected<ProjectedEntity, ir::Failure> project_wrong_hidden(
    ir::EntityRef node, ReadIntentFlow&) {
    ir::Entity entity;
    entity.id = node.id;
    entity.type = "test.wrong-hidden";
    entity.display_name = "wrong-hidden";
    return ProjectedEntity{std::move(entity), {"missing-child"}};
}

inline bool create_marked(Interpreter& interpreter, std::string_view id,
                          std::string_view data_kind) {
    return interpreter.dispatch(ir::CreateNode{std::string{id}, "svg:g"}).ok() &&
           interpreter
               .dispatch(ir::WriteProperty{
                   {std::string{id}, "data-kind"},
                   std::string{data_kind}})
               .ok();
}

inline CommandResult show_left_twice(ParsedCommandView, ir::ReadFlow& flow) {
    const Result first =
        flow.execute(ir::Show{ir::EntityRef::named("left")});
    if (!first.ok()) return first;
    return flow.execute(ir::Show{ir::EntityRef::named("left")});
}

inline ir::Result handle(ir::OperationKind, const ir::Operation&,
                         const TargetContext&, IntentFlow&) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.summary = "test operation";
    return Result{ir::ResultKind::Change, std::move(report)};
}

class FakeDirectoryReader final : public DirectoryReader {
public:
    explicit FakeDirectoryReader(
        std::expected<DirectoryView, std::string> value)
        : value_(std::move(value)) {}

    std::expected<DirectoryView, std::string> read_current() override {
        return value_;
    }

private:
    std::expected<DirectoryView, std::string> value_;
};

void check_directory();
void check_registration();
void check_selection();
void check_projection_failures();

}  // namespace interpreter_test

#define CHECK(condition) \
    interpreter_test::check((condition), #condition, __LINE__)
