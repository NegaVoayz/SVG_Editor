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
#include "FixtureColor.hh"

namespace {

using namespace svg_editor;

#if FIXTURE_COMMANDS
#if FIXTURE_LATE_COMMAND_FAILURE
constexpr std::array command_manifest{
    std::string_view{"late-valid"},
};
#elif FIXTURE_SECOND || FIXTURE_DATA
constexpr std::array command_manifest{
    std::string_view{"firstwin"},
    std::string_view{"echoargs"},
};
#else
constexpr std::array command_manifest{
    std::string_view{"firstwin"}, std::string_view{"echoargs"},
    std::string_view{"make"},     std::string_view{"badread"},
    std::string_view{"say"},      std::string_view{"one"},
    std::string_view{"explode"},
};
#endif
#else
constexpr std::array<std::string_view, 0> command_manifest{};
#endif

#if FIXTURE_DATA
constexpr std::array shape_manifest{
    std::string_view{"fixture"},
};
#else
constexpr std::array<std::string_view, 0> shape_manifest{};
#endif

constexpr std::array<std::string_view, 0> decorator_manifest{};
constexpr std::array<std::string_view, 0> attribute_manifest{};
constexpr plugin::PluginManifest manifest{
    std::string_view{"fixture.plugin"}, shape_manifest, command_manifest,
    decorator_manifest, attribute_manifest};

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

plugin::CommandResult make(plugin::ParsedCommandView, ir::Flow& flow,
                           interpreter::IntentFlow&) {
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

plugin::CommandResult explode(plugin::ParsedCommandView, ir::Flow&,
                              interpreter::IntentFlow&) {
    throw std::runtime_error("fixture exploded");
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

SVG_EDITOR_PLUGIN_EXPORT const svg_editor::plugin::PluginManifest*
svg_editor_plugin_manifest() {
    return &manifest;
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
    add_command(commands, "say", "describe a node's fill",
                &fixture_commands::say);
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
