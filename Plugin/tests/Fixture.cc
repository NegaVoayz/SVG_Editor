#include <cstdint>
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

#if !FIXTURE_SECOND && !FIXTURE_DATA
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

std::string color_word(const ir::Value& value) {
    if (const auto* paint = std::get_if<Paint>(&value)) {
        const std::string text = to_text(*paint);
        if (text.find("red") != std::string::npos) return "red";
        if (text.find("green") != std::string::npos) return "green";
        if (text.find("blue") != std::string::npos) return "blue";
    }
    return "old";
}

plugin::CommandResult say(plugin::ParsedCommandView command, ir::Flow& flow) {
    if (command.arguments().size() != 1) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"fixture.test", "usage", "say takes '<id>'"}};
    }
    const std::string id = command.arguments().front();
    const ir::Result read = flow.execute(
        ir::ReadProperty{ir::PropertyRef{id, "fill"}});
    if (!read.ok()) return read;
    const auto* view = std::get_if<ir::View>(&read.result);
    const auto* property =
        view == nullptr ? nullptr : std::get_if<ir::PropertyView>(view);
    if (property == nullptr || !property->value) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"fixture.test", "missing-fill", "no fill to describe"}};
    }

    const std::string text_id = id + "-color";
    const ir::Operation operations[]{
        ir::CreateNode{text_id, "svg:text"},
        ir::WriteProperty{{text_id, "x"}, Length{0.0F, Length::Unit::UserUnit}},
        ir::WriteProperty{{text_id, "y"}, Length{0.0F, Length::Unit::UserUnit}},
        ir::WriteProperty{{text_id, "content"}, color_word(*property->value)},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = submit(flow, operation)) {
            return std::move(*failed);
        }
    }
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "say";
    report.summary = "said " + color_word(*property->value);
    return ir::Result{report.kind, std::move(report)};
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
std::optional<interpreter::ProjectedEntity> project(
    ir::EntityRef, interpreter::ReadIntentFlow&) {
    return std::nullopt;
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
std::optional<interpreter::ProjectedEntity> bad_project(
    ir::EntityRef, interpreter::ReadIntentFlow&) {
    return std::nullopt;
}
#endif

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

#if FIXTURE_COMMANDS
SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("firstwin", "first registration wins", &first)) {
        throw std::runtime_error("could not register firstwin");
    }
    if (!commands.add("echoargs", "echo parsed words", &echo)) {
        throw std::runtime_error("could not register echoargs");
    }
#if !FIXTURE_SECOND && !FIXTURE_DATA
    if (!commands.add("make", "create through an IR flow", &make)) {
        throw std::runtime_error("could not register make");
    }
    if (!commands.add("badread", "attempt a write through a ReadFlow",
                      &badread)) {
        throw std::runtime_error("could not register badread");
    }
    if (!commands.add("say", "describe a node's fill", &say)) {
        throw std::runtime_error("could not register say");
    }
    if (!commands.add("one", "one-shot command",
                      svg_editor::interpreter::UserCommandHandler{
                          svg_editor::interpreter::UserOneShotFn{&one}})) {
        throw std::runtime_error("could not register one");
    }
    if (!commands.add("explode", "throw from the plugin", &explode)) {
        throw std::runtime_error("could not register explode");
    }
#endif
#if !FIXTURE_SECOND && FIXTURE_DATA
    if (!commands.add("tree", "must be rejected as reserved", &echo)) {
        throw std::runtime_error("could not stage reserved command");
    }
#endif
}
#endif

#if FIXTURE_DATA
SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    if (!data.add(interpreter::DataRegistration{
            "fixture.test",
            ir::TypeDescriptor{std::string{FIXTURE_TYPE},
                               std::string{FIXTURE_TYPE}, "fixture", {}},
            &project})) {
        throw std::runtime_error("could not register fixture data");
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
        "bad", ir::TypeDescriptor{"bad.type", "bad.type", "bad",
                                  {{"same", ir::ValueKind::Text},
                                   {"same", ir::ValueKind::Text}}},
        &bad_project};
    if (!data.add(std::move(registration))) {
        throw std::runtime_error("invalid fixture schema");
    }
}
#endif
