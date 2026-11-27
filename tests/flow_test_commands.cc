#include "flow_test_shared.hh"

#include <array>
#include <stdexcept>
#include <variant>
#include <vector>

namespace flow_test {

namespace {

template<typename Fn>
ir::Result dynamic_write(ir::Flow& flow, Fn action) {
    if (!action(flow)) return failure("write", "dynamic command failed");
    return report("dynamic command completed");
}

std::optional<ElementShape> element_shape(const Outcome& outcome) {
    const auto* view = std::get_if<NodeView>(&outcome.view());
    if (view == nullptr) return std::nullopt;
    const auto* shape = std::get_if<ElementShape>(&view->shape);
    if (shape == nullptr) return std::nullopt;
    return *shape;
}

std::optional<std::string> staged_class(IntentFlow& intents,
                                        const NodeRef& node) {
    const Outcome read = intents.execute(Show{node});
    if (!read.ok()) return std::nullopt;
    const std::optional<ElementShape> shape = element_shape(read);
    if (!shape) return std::nullopt;
    return shape->identity_attr.class_;
}

std::optional<ir::Result> write_class(IntentFlow& intents,
                                      const NodeRef& node) {
    const Outcome outcome =
        intents.execute(Set<svg_editor::edit_field::Class>{node, "flow-moved"});
    if (outcome.ok()) return std::nullopt;
    return failure("write", "first intent failed");
}

std::optional<ir::Result> verify_class(IntentFlow& intents,
                                       const NodeRef& node) {
    const std::optional<std::string> value = staged_class(intents, node);
    if (value && *value == "flow-moved") return std::nullopt;
    return failure("read-your-write", "staged class was not visible");
}

std::optional<ir::Result> write_opacity(IntentFlow& intents,
                                        const NodeRef& node) {
    const Outcome outcome =
        intents.execute(Set<svg_editor::edit_field::Opacity>{node, 0.5F});
    if (outcome.ok()) return std::nullopt;
    return failure("write", "second intent failed");
}

std::optional<ir::Result> first_failure(
    std::initializer_list<std::optional<ir::Result>> failures) {
    for (const auto& failure_value : failures) {
        if (failure_value) return failure_value;
    }
    return std::nullopt;
}

ir::Result say_write(ir::Flow& flow, IntentFlow& intents) {
    const ir::Result fill = flow.execute(
        ir::ReadProperty{ir::PropertyRef{"paint", "fill"}});
    if (!fill.ok()) return fill;
    return dynamic_write(flow, [&intents](ir::Flow& target) {
        const NodeRef node{SvgIdRef{"paint-color"}};
        return submit(target, ir::CreateNode{"paint-color", "svg:text"}) &&
               intents.execute(Set<svg_editor::edit_field::X>{node, units(0.0F)}).ok() &&
               intents.execute(
                   Set<svg_editor::edit_field::Content>{node, "green"}).ok();
    });
}

ir::Result nested_file(ir::Flow& flow, IntentFlow&) {
    return flow.execute(ir::Read{"unused.svg"});
}

ir::Result nested_history(ir::Flow& flow, IntentFlow&) {
    return flow.execute(ir::Undo{});
}

ir::Result exception_scenario(ir::Flow& flow, IntentFlow&) {
    static_cast<void>(flow.execute(ir::CreateNode{"temporary", "svg:g"}));
    throw std::runtime_error("flow exploded");
}

ir::Result rollback_scenario(ir::Flow& flow, IntentFlow&) {
    if (!submit(flow, ir::CreateNode{"temporary", "svg:g"})) {
        return failure("write", "create failed");
    }
    return flow.execute(ir::SetProperty{
        ir::EntityRef::named("temporary"), "not-an-attribute", "x"});
}

ir::Result poison_scenario(ir::Flow& flow, IntentFlow&) {
    static_cast<void>(flow.execute(ir::SetProperty{
        ir::EntityRef::named("base"), "not-an-attribute", "x"}));
    static_cast<void>(
        flow.execute(ir::CreateNode{"must-not-commit", "svg:g"}));
    return report("an ignored failure cannot make the flow commit");
}

ir::Result intent_rst_scenario(ir::Flow&, IntentFlow& intents) {
    const Outcome first =
        intents.execute(Show{NodeRef{SvgIdRef{"missing"}}});
    if (first.ok()) return failure("rst", "the first read unexpectedly succeeded");
    const Outcome second = intents.execute(Set<svg_editor::edit_field::Class>{
        NodeRef{SvgIdRef{"base"}}, "must-not-stick"});
    intent_rst_observed = !second.ok();
    return report("the intent flow is closed after its first failure");
}

ir::Result default_write(ir::Flow& flow, IntentFlow& intents) {
    if (!submit(flow, ir::CreateNode{"branch-five", "svg:g"})) {
        return failure("write", "create failed");
    }
    if (!intents.execute(Set<svg_editor::edit_field::Class>{
            NodeRef{SvgIdRef{"branch-five"}}, "generated"}).ok()) {
        return failure("write", "write failed");
    }
    return flow.execute(ir::ReadProperty{{"branch-five", "class"}});
}

using ScenarioAction = ir::Result (*)(ir::Flow&, IntentFlow&);

struct Scenario {
    std::string_view name;
    ScenarioAction run;
};

const Scenario& scenario(std::string_view name) {
    static const std::array<Scenario, 6> scenarios{{
        {"nested-file", &nested_file},
        {"nested-history", &nested_history},
        {"exception", &exception_scenario},
        {"rollback", &rollback_scenario},
        {"poison", &poison_scenario},
        {"intent-rst", &intent_rst_scenario},
    }};
    return *std::ranges::find_if(
        scenarios, [name](const Scenario& item) { return item.name == name; });
}

bool known_scenario(std::string_view name) {
    static constexpr std::array<std::string_view, 6> names{
        "nested-file", "nested-history", "exception", "rollback", "poison",
        "intent-rst"};
    return std::ranges::find(names, name) != names.end();
}

}  // namespace

std::expected<ProjectedEntity, ir::Failure> project_flow(
    ir::EntityRef node, ReadIntentFlow& flow) {
    const Outcome shown =
        flow.execute(Show{NodeRef{SvgIdRef{node.id}}});
    if (!shown.ok()) {
        return std::unexpected(ir::Failure{
            "flow-test", "projection-read", "the flow anchor could not be read"});
    }
    const std::optional<ElementShape> shape = element_shape(shown);
    if (!shape) {
        return std::unexpected(ir::Failure{
            "flow-test", "projection-read", "the flow anchor is not an element"});
    }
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
    const NodeRef node{SvgIdRef{target.entity->id}};
    if (std::optional<ir::Result> problem =
            first_failure({write_class(intents, node),
                           verify_class(intents, node),
                           write_opacity(intents, node)})) {
        return std::move(*problem);
    }
    return report("intent flow completed");
}

CommandResult bad_read(ParsedCommandView, ir::ReadFlow& flow) {
    return flow.execute(ir::CreateNode{"forbidden", "svg:g"});
}

CommandResult read_change(ParsedCommandView, ir::ReadFlow& flow) {
    return flow.execute(ir::HasChanged{ir::EntityRef::named("base")});
}

CommandResult write_flow(ParsedCommandView command, ir::Flow& flow,
                         interpreter::IntentFlow& intents) {
    if (command.name() == "say") return say_write(flow, intents);
    const auto scenario_name = [&] -> std::string {
        if (command.arguments().empty()) return {};
        return command.arguments().front();
    }();
    if (known_scenario(scenario_name)) {
        return scenario(scenario_name).run(flow, intents);
    }
    return default_write(flow, intents);
}

std::expected<ir::Operation, ir::Failure> one_shot(ParsedCommandView) {
    return ir::Operation{ir::Undo{}};
}

CommandResult invoke(Interpreter& interpreter, UserCommandHandler handler,
                     std::vector<std::string> words) {
    return interpreter.invoke_command(std::move(handler),
                                      ParsedCommandView{words});
}

}  // namespace flow_test
