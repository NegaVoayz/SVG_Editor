#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Plugin.hh"

namespace {

using namespace svg_editor;

#if FIXTURE_COMMANDS
ir::Result first(plugin::ParsedCommandView, plugin::PluginSession&) {
#if FIXTURE_SECOND
    return ir::Result{ir::ResultKind::View, ir::View{ir::TextValue{"second"}}};
#else
    return ir::Result{ir::ResultKind::View, ir::View{ir::TextValue{"first"}}};
#endif
}

ir::Result echo(plugin::ParsedCommandView command, plugin::PluginSession&) {
    std::string text;
    for (const std::string& word : command.words) {
        if (!text.empty()) text += '|';
        text += word;
    }
    return ir::Result{ir::ResultKind::View, ir::View{ir::TextValue{std::move(text)}}};
}

#if !FIXTURE_SECOND
ir::Result make(plugin::ParsedCommandView, plugin::PluginSession& session) {
    return session.submit(operation::Operation{
        operation::Create{operation::CreateGroup{"fixture-created"}}});
}

ir::Result explode(plugin::ParsedCommandView, plugin::PluginSession&) {
    throw std::runtime_error("fixture exploded");
}
#endif
#endif

#if FIXTURE_DATA
std::optional<interpreter::ProjectedEntity> project(
    Id, interpreter::BackendSession&) {
    return std::nullopt;
}
#endif

#if FIXTURE_OPERATIONS
std::expected<operation::ExtensionOperation, ir::Failure> parse_extension(
    interpreter::ParsedOperationView operation) {
    if (!operation.arguments.empty()) {
        return std::unexpected(
            ir::Failure{"fixture", "parse", "fixture operation takes no arguments"});
    }
    return operation::ExtensionOperation{
        std::string{FIXTURE_TYPE}, std::string{operation.phrase}, {}};
}

interpreter::PluginResult translate_extension(
    const operation::ExtensionOperation&, interpreter::BackendSession&) {
    ir::Report report;
    report.kind = ir::ResultKind::View;
    report.operation = "fixture";
    report.summary = "fixture operation";
    return interpreter::PluginResult::reported(std::move(report));
}

interpreter::PluginResult intercept(const Intent&, interpreter::BackendSession&, Id) {
    return interpreter::PluginResult::pass();
}
#endif

#if FIXTURE_BAD_REGISTRATION
std::optional<interpreter::ProjectedEntity> bad_project(
    Id, interpreter::BackendSession&) {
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
    if (!commands.add("firstwin", "first registration wins",
                      svg_editor::plugin::EffectHint::Reads, &first)) {
        throw std::runtime_error("could not register firstwin");
    }
    if (!commands.add("echoargs", "echo parsed words",
                      svg_editor::plugin::EffectHint::Reads, &echo)) {
        throw std::runtime_error("could not register echoargs");
    }
#if !FIXTURE_SECOND
    if (!commands.add("make", "create through a frontend operation",
                      svg_editor::plugin::EffectHint::MayChange, &make)) {
        throw std::runtime_error("could not register make");
    }
    if (!commands.add("explode", "throw from the plugin",
                      svg_editor::plugin::EffectHint::Reads, &explode)) {
        throw std::runtime_error("could not register explode");
    }
    if (!commands.add("tree", "must be rejected as reserved",
                      svg_editor::plugin::EffectHint::Reads, &echo)) {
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
            ir::TypeDescriptor{std::string{FIXTURE_TYPE}, "fixture", {}}, &project})) {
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
        interpreter::ExtensionDeclaration{"fixture create", "run the fixture operation",
                                          &parse_extension,
                                          &translate_extension},
        &intercept,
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
        "bad", ir::TypeDescriptor{"bad.type", "bad",
                                  {{"same", ir::ValueKind::Text},
                                   {"same", ir::ValueKind::Text}}},
        &bad_project};
    if (!data.add(std::move(registration))) {
        throw std::runtime_error("invalid fixture schema");
    }
}
#endif
