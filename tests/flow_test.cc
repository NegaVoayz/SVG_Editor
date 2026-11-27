#include <cmath>
#include <cstdio>
#include <expected>
#include <generator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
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

LengthPercentage units(float value) {
    return Length{value, Length::Unit::UserUnit};
}

ir::Result report(std::string summary) {
    ir::Report value;
    value.kind = ir::ResultKind::Change;
    value.operation = "flow-test";
    value.summary = std::move(summary);
    return ir::Result{value.kind, std::move(value)};
}

ir::Result failure(std::string code, std::string message) {
    return ir::Result{
        ir::ResultKind::Unknown,
        ir::Failure{"flow-test", std::move(code), std::move(message)}};
}

bool submit(ir::Flow& flow, ir::Operation operation) {
    return flow.execute(std::move(operation)).ok();
}

std::optional<ProjectedEntity> project_flow(
    ir::EntityRef node, ReadIntentFlow& flow) {
    const Outcome shown =
        flow.execute(ReadIntent{Show{NodeRef{SvgIdRef{node.id}}}});
    if (!shown.ok()) return std::nullopt;
    const auto* view = std::get_if<NodeView>(&shown.view());
    if (view == nullptr) return std::nullopt;
    const auto* shape = std::get_if<ElementShape>(&view->shape);
    if (shape == nullptr) return std::nullopt;
    ir::Entity entity;
    entity.id = shape->identity_attr.id;
    entity.type = "test.flow";
    entity.display_name = "flow";
    return ProjectedEntity{std::move(entity), {}};
}

std::generator<std::string> empty_brief(const ir::Entity&,
                                        ReadIntentFlow&) {
    co_yield "";
    co_yield " \t";
}

std::generator<std::string> decorated_brief(const ir::Entity&,
                                            ReadIntentFlow&) {
    co_yield "  (decorated)  ";
}

ir::Result move_flow(ir::OperationKind, const ir::Operation&,
                     const TargetContext& target, IntentFlow& intents) {
    if (!target.entity) return failure("target", "missing target");
    const std::string id = target.entity->id;
    const NodeRef node{SvgIdRef{id}};
    if (!intents.execute(TreeIntent{SetField{node, "x", units(5.0F)}}).ok()) {
        return failure("write", "first intent failed");
    }
    const Outcome read =
        intents.execute(ReadIntent{Show{node}});
    const auto* view =
        read.ok() ? std::get_if<NodeView>(&read.view()) : nullptr;
    const auto* shape =
        view == nullptr ? nullptr : std::get_if<ElementShape>(&view->shape);
    const auto* data =
        shape == nullptr ? nullptr : std::get_if<Shape>(&shape->data);
    const auto* rect =
        data == nullptr ? nullptr : std::get_if<Shape::Rect>(&data->specific);
    if (rect == nullptr || std::abs(numeric_value(rect->x) - 5.0F) > 0.0001F) {
        return failure("read-your-write", "staged x was not visible");
    }
    if (!intents.execute(TreeIntent{SetField{node, "y", units(7.0F)}}).ok()) {
        return failure("write", "second intent failed");
    }
    return report("intent flow completed");
}

CommandResult bad_read(ParsedCommandView, ir::ReadFlow& flow) {
    return flow.execute(ir::CreateNode{"forbidden", "svg:g"});
}

CommandResult read_change(ParsedCommandView, ir::ReadFlow& flow) {
    return flow.execute(ir::HasChanged{ir::EntityRef::named("base")});
}

CommandResult write_flow(ParsedCommandView command, ir::Flow& flow) {
    if (command.name() == "say") {
        const ir::Result fill = flow.execute(
            ir::ReadProperty{ir::PropertyRef{"paint", "fill"}});
        if (!fill.ok()) return fill;
        if (!submit(flow, ir::CreateNode{"paint-color", "svg:text"}) ||
            !submit(flow, ir::WriteProperty{{"paint-color", "x"},
                                            units(0.0F)}) ||
            !submit(flow, ir::WriteProperty{{"paint-color", "content"},
                                            std::string{"green"}})) {
            return failure("write", "dynamic command failed");
        }
        return report("say completed");
    }
    const std::string scenario =
        command.arguments().empty() ? std::string{} : command.arguments().front();
    if (scenario == "nested-file") return flow.execute(ir::Read{"unused.svg"});
    if (scenario == "nested-history") return flow.execute(ir::Undo{});
    if (scenario == "exception") {
        static_cast<void>(
            flow.execute(ir::CreateNode{"temporary", "svg:g"}));
        throw std::runtime_error("flow exploded");
    }
    if (scenario == "rollback") {
        if (!submit(flow, ir::CreateNode{"temporary", "svg:g"})) {
            return failure("write", "create failed");
        }
        return flow.execute(ir::WriteProperty{
            {"temporary", "not-an-attribute"}, std::string{"x"}});
    }
    if (!submit(flow, ir::CreateNode{"branch-five", "svg:g"})) {
        return failure("write", "create failed");
    }
    if (!submit(flow, ir::WriteProperty{{"branch-five", "class"},
                                        std::string{"generated"}})) {
        return failure("write", "write failed");
    }
    const ir::Result read =
        flow.execute(ir::ReadProperty{{"branch-five", "class"}});
    if (!read.ok()) return read;
    return report("write flow completed");
}

std::expected<ir::Operation, ir::Failure> one_shot(ParsedCommandView) {
    return ir::Operation{ir::Undo{}};
}

CommandResult invoke(Interpreter& interpreter, UserCommandHandler handler,
                     std::vector<std::string> words) {
    return interpreter.invoke_command(std::move(handler),
                                      ParsedCommandView{words});
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{document, planner};

    CHECK(interpreter.dispatch(ir::Init{}).ok());
    CHECK(interpreter.dispatch(ir::CreateNode{"base", "svg:rect"}).ok());
    const std::size_t before_change_checks = document.depth();
    const ir::Result fresh =
        interpreter.query(ir::HasChanged{ir::EntityRef::named("base")});
    CHECK(fresh.ok());
    const auto* fresh_view = std::get_if<ir::View>(&fresh.result);
    if (const auto* change =
            fresh_view == nullptr ? nullptr : std::get_if<ir::ChangeView>(fresh_view)) {
        CHECK(!change->changed);
        CHECK(change->node.id == "base");
    } else {
        CHECK(false);
    }
    CHECK(interpreter.dispatch(ir::WriteProperty{{"base", "x"}, units(1.0F)}).ok());
    const ir::Result changed =
        interpreter.query(ir::HasChanged{ir::EntityRef::named("base")});
    CHECK(changed.ok());
    const auto* changed_view = std::get_if<ir::View>(&changed.result);
    if (const auto* change = changed_view == nullptr
                                  ? nullptr
                                  : std::get_if<ir::ChangeView>(changed_view)) {
        CHECK(change->changed);
    } else {
        CHECK(false);
    }
    CHECK(document.depth() == before_change_checks + 1);

    const CommandResult read_through_flow = invoke(
        interpreter, UserCommandHandler{UserReadFn{&read_change}},
        {"readchange"});
    const auto& flow_change = std::get<ir::Result>(read_through_flow);
    CHECK(flow_change.ok());
    const auto* flow_change_view = std::get_if<ir::View>(&flow_change.result);
    if (const auto* change = flow_change_view == nullptr
                                  ? nullptr
                                  : std::get_if<ir::ChangeView>(flow_change_view)) {
        CHECK(change->changed);
    } else {
        CHECK(false);
    }

    DataPluginSet data;
    CHECK(data.add(DataRegistration{
        "test.flow", ir::TypeDescriptor{"test.flow", "test.flow", "flow", {}},
        &project_flow}));
    interpreter.merge(data, "flow-test");

    BriefPluginSet briefs;
    CHECK(briefs.add(BriefRegistration{
        "test.empty", "test.flow", &empty_brief}));
    CHECK(briefs.add(BriefRegistration{
        "test.decorated", "test.flow", &decorated_brief}));
    interpreter.merge(briefs, "flow-test");
    const ir::Result decorated =
        interpreter.query(ir::Brief{ir::EntityRef::named("base")});
    CHECK(decorated.ok());
    const auto* decoratedView = std::get_if<ir::View>(&decorated.result);
    const auto* decoratedBrief =
        decoratedView == nullptr
            ? nullptr
            : std::get_if<ir::BriefView>(decoratedView);
    CHECK(decoratedBrief != nullptr);
    if (decoratedBrief != nullptr) {
        CHECK(decoratedBrief->text.ends_with(" (decorated)"));
        CHECK(decoratedBrief->text.find("  ") == std::string::npos);
    }

    OperationPluginSet operations;
    CHECK(operations.add(OperationRegistration{
        "test.flow", "test.flow", {{ir::OperationKind::Move, &move_flow}}}));
    interpreter.merge(operations, "flow-test");

    const std::size_t before_move = document.depth();
    const ir::Result moved =
        interpreter.dispatch(ir::Move{ir::EntityRef::named("base"),
                                      units(5.0F), units(7.0F)});
    CHECK(moved.ok());
    CHECK(document.depth() == before_move + 1);

    const ir::Result missing =
        interpreter.dispatch(ir::Delete{ir::EntityRef::named("base")});
    CHECK(!missing.ok());
    if (const auto* error = std::get_if<ir::Failure>(&missing.result)) {
        CHECK(error->code == "unsupported-operation");
    }

    const CommandResult read_failure = invoke(
        interpreter, UserCommandHandler{UserReadFn{&bad_read}}, {"badread"});
    const auto& read_result = std::get<ir::Result>(read_failure);
    CHECK(!read_result.ok());
    if (const auto* error = std::get_if<ir::Failure>(&read_result.result)) {
        CHECK(error->code == "write-in-read-flow");
    }
    CHECK(!document.find("forbidden").has_value());

    const std::size_t before_write = document.depth();
    const CommandResult wrote = invoke(
        interpreter, UserCommandHandler{UserWriteFn{&write_flow}}, {"write"});
    CHECK(std::get<ir::Result>(wrote).ok());
    CHECK(document.depth() == before_write + 1);
    CHECK(document.find("branch-five").has_value());

    CHECK(interpreter.dispatch(ir::CreateNode{"paint", "svg:rect"}).ok());
    CHECK(interpreter.dispatch(ir::WriteProperty{
              {"paint", "fill"},
              Paint{Color{Color::Named{Color::NamedColorId::Green}}}}).ok());
    const std::size_t before_say = document.depth();
    const CommandResult said = invoke(
        interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"say", "paint"});
    CHECK(std::get<ir::Result>(said).ok());
    CHECK(document.depth() == before_say + 1);
    CHECK(document.find("paint-color").has_value());

    const std::size_t before_rollback = document.depth();
    const CommandResult rolled_back = invoke(
        interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write", "rollback"});
    CHECK(!std::get<ir::Result>(rolled_back).ok());
    CHECK(document.depth() == before_rollback);
    CHECK(!document.find("temporary").has_value());

    for (const std::string scenario : {"nested-file", "nested-history"}) {
        const CommandResult nested = invoke(
            interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
            {"write", scenario});
        CHECK(!std::get<ir::Result>(nested).ok());
    }

    const CommandResult thrown = invoke(
        interpreter, UserCommandHandler{UserWriteFn{&write_flow}},
        {"write", "exception"});
    CHECK(!std::get<ir::Result>(thrown).ok());
    CHECK(!document.find("temporary").has_value());

    const std::size_t before_undo = document.position();
    const CommandResult undone = invoke(
        interpreter, UserCommandHandler{UserOneShotFn{&one_shot}}, {"one"});
    CHECK(std::get<ir::Result>(undone).ok());
    CHECK(document.position() != before_undo);

    return failures == 0 ? 0 : 1;
}
