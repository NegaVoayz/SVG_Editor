#include <cstdint>
#include <array>
#include <expected>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "Plugin.hh"

namespace {

using namespace svg_editor;

#if FIXTURE_COMMANDS
plugin::CommandResult first(plugin::ParsedCommandView, ir::ReadFlow&) {
#if FIXTURE_SECOND
    return plugin::CommandOutput{"second"};
#else
    return plugin::CommandOutput{"first"};
#endif
}

plugin::CommandResult echo(plugin::ParsedCommandView command,
                           ir::ReadFlow&) {
    std::string text;
    for (const std::string& word : command.words) {
        if (!text.empty()) text += '|';
        text += word;
    }
    return plugin::CommandOutput{std::move(text)};
}

#if !FIXTURE_SECOND && !FIXTURE_DATA && !FIXTURE_LATE_COMMAND_FAILURE
std::optional<ir::Result> submit(ir::Flow& flow, ir::Operation operation) {
    ir::Result result = flow.execute(std::move(operation));
    if (!result.ok()) return result;
    return std::nullopt;
}

plugin::CommandResult make(plugin::ParsedCommandView, ir::Flow& flow) {
    if (std::optional<ir::Result> failed =
            submit(flow, ir::CreateNode{"fixture-created", "svg:g"})) {
        return std::move(*failed);
    }
    return plugin::CommandOutput{"fixture-created"};
}

plugin::CommandResult badread(plugin::ParsedCommandView,
                              ir::ReadFlow& flow) {
    return flow.execute(ir::CreateNode{"forbidden", "svg:g"});
}

plugin::CommandResult explode(plugin::ParsedCommandView, ir::Flow&) {
    throw std::runtime_error("fixture exploded");
}

std::string paint_word(const Paint& paint) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 3>
        words{{{"red", "red"}, {"green", "green"}, {"blue", "blue"}}};
    const std::string text = to_text(paint);
    for (const auto& [needle, word] : words) {
        if (text.find(needle) != std::string::npos) return std::string{word};
    }
    return "old";
}

std::string color_word(const ir::Value& value) {
    const auto* paint = std::get_if<Paint>(&value);
    if (paint == nullptr) return "old";
    return paint_word(*paint);
}

std::optional<ir::Result> usage_error(plugin::ParsedCommandView command) {
    if (command.arguments().size() == 1) return std::nullopt;
    return ir::Result{
        ir::ResultKind::Unknown,
        ir::Failure{"fixture.test", "usage", "say takes '<id>'"}};
}

const ir::PropertyView* property_view(const ir::Result& result) {
    if (!result.ok()) return nullptr;
    const auto* view = std::get_if<ir::View>(&result.result);
    if (view == nullptr) return nullptr;
    return std::get_if<ir::PropertyView>(view);
}

std::optional<ir::Value> fill_value(const ir::Result& result) {
    const auto* property = property_view(result);
    if (property == nullptr || !property->value) return std::nullopt;
    return *property->value;
}

std::variant<ir::Value, ir::Result> fill_of(ir::Flow& flow,
                                            const std::string& id) {
    const ir::Result read =
        flow.execute(ir::ReadProperty{ir::PropertyRef{id, "fill"}});
    if (!read.ok()) return read;
    const std::optional<ir::Value> value = fill_value(read);
    if (!value) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"fixture.test", "missing-fill",
                        "no fill to describe"}};
    }
    return *value;
}

ir::Result add_color_text(ir::Flow& flow, const std::string& id,
                          const ir::Value& fill) {
    const std::string text_id = id + "-color";
    const std::string word = color_word(fill);
    const ir::Operation operations[]{
        ir::CreateNode{text_id, "svg:text"},
        ir::WriteProperty{{text_id, "x"}, Length{0.0F, Length::Unit::UserUnit}},
        ir::WriteProperty{{text_id, "y"}, Length{0.0F, Length::Unit::UserUnit}},
        ir::WriteProperty{{text_id, "content"}, word},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = submit(flow, operation)) {
            return std::move(*failed);
        }
    }
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "say";
    report.summary = "said " + word;
    return ir::Result{report.kind, std::move(report)};
}

plugin::CommandResult say(plugin::ParsedCommandView command, ir::Flow& flow) {
    if (std::optional<ir::Result> error = usage_error(command)) {
        return std::move(*error);
    }
    const std::string id = command.arguments().front();
    const std::variant<ir::Value, ir::Result> fill = fill_of(flow, id);
    if (const auto* error = std::get_if<ir::Result>(&fill)) return *error;
    return add_color_text(flow, id, std::get<ir::Value>(fill));
}

std::expected<ir::Operation, ir::Failure> one(
    plugin::ParsedCommandView command) {
    if (!command.arguments().empty()) {
        return std::unexpected(ir::Failure{
            "fixture.test", "usage", "one takes no arguments"});
    }
    return ir::Operation{ir::Show{}};
}
#endif
#endif

#if FIXTURE_DATA
std::expected<interpreter::ProjectedEntity, ir::Failure> project(
    ir::EntityRef node, interpreter::ReadIntentFlow&) {
    ir::Entity entity;
    entity.id = node.id;
    entity.type = FIXTURE_TYPE;
    entity.display_name = "fixture";
    return interpreter::ProjectedEntity{std::move(entity), {}};
}
#endif

#if FIXTURE_OPERATIONS
ir::Result move_fixture(ir::OperationKind, const ir::Operation&,
                        const interpreter::TargetContext&,
                        interpreter::IntentFlow&) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "fixture";
    report.summary = "fixture operation";
    return ir::Result{report.kind, std::move(report)};
}
#endif

#if FIXTURE_BAD_REGISTRATION
std::expected<interpreter::ProjectedEntity, ir::Failure> bad_project(
    ir::EntityRef node, interpreter::ReadIntentFlow&) {
    ir::Entity entity;
    entity.id = node.id;
    entity.type = "bad.type";
    entity.display_name = "bad";
    return interpreter::ProjectedEntity{std::move(entity), {}};
}
#endif

#if FIXTURE_COMMANDS && !FIXTURE_LATE_COMMAND_FAILURE
void add_command(svg_editor::plugin::CommandSet& commands,
                 std::string name, std::string description,
                 svg_editor::plugin::UserCommandHandler handler) {
    if (!commands.add(name, description, std::move(handler))) {
        throw std::runtime_error("could not register " + name);
    }
}
#endif

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

#if FIXTURE_COMMANDS
namespace {

#if FIXTURE_LATE_COMMAND_FAILURE
void stage_commands(svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("late-valid", "must stay unpublished", &first)) {
        throw std::runtime_error("could not stage late-valid");
    }
    static_cast<void>(commands.add("", "invalid late registration", &echo));
}
#else
void stage_flow_commands(svg_editor::plugin::CommandSet& commands) {
#if !FIXTURE_SECOND && !FIXTURE_DATA
    add_command(commands, "make", "create through an IR flow", &make);
    add_command(commands, "badread", "attempt a write through a ReadFlow",
                &badread);
    add_command(commands, "say", "describe a node's fill", &say);
    add_command(
        commands, "one", "one-shot command",
        svg_editor::interpreter::UserCommandHandler{
            svg_editor::interpreter::UserOneShotFn{&one}});
    add_command(commands, "explode", "throw from the plugin", &explode);
#else
    static_cast<void>(commands);
#endif
}

void stage_data_command(svg_editor::plugin::CommandSet& commands) {
#if !FIXTURE_SECOND && FIXTURE_DATA
    add_command(commands, "tree", "must be rejected as reserved", &echo);
#else
    static_cast<void>(commands);
#endif
}

void stage_commands(svg_editor::plugin::CommandSet& commands) {
    add_command(commands, "firstwin", "first registration wins", &first);
    add_command(commands, "echoargs", "echo parsed words", &echo);
    stage_flow_commands(commands);
    stage_data_command(commands);
}
#endif

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    stage_commands(commands);
}
#endif

#if FIXTURE_DATA
SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    if (!data.add(interpreter::DataRegistration{
            "fixture.test",
            ir::TypeDescriptor{std::string{FIXTURE_TYPE},
                               "svg:g", "fixture", {}},
            DataKind::parse("fixture"),
            &project})) {
        throw std::runtime_error("could not register fixture data: " +
                                 data.warnings().back());
    }
}
#endif

#if FIXTURE_OPERATIONS
SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    interpreter::OperationRegistration registration{
        "fixture.test",
        std::string{FIXTURE_TYPE},
        {{ir::OperationKind::Move, &move_fixture}},
    };
    if (!operations.add(std::move(registration))) {
        throw std::runtime_error("could not register fixture operations");
    }
}
#endif

#if FIXTURE_BAD_REGISTRATION
SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    interpreter::DataRegistration registration{
        "bad", ir::TypeDescriptor{"bad.type", "svg:g", "bad",
                                  {{"same", ir::ValueKind::Text},
                                   {"same", ir::ValueKind::Text}}},
        DataKind::parse("bad"),
        &bad_project};
    if (!data.add(std::move(registration))) {
        throw std::runtime_error("invalid fixture schema");
    }
}
#endif
