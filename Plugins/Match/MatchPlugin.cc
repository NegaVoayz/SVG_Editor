#include "MatchCommon.hh"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Plugin.hh"

namespace {

constexpr std::array shapes{
    std::string_view{"match"},
};
constexpr std::array commands{
    std::string_view{"create match"},
};
constexpr std::array decorators{
    svg_editor::match_plugin::plugin_id,
};
constexpr std::array attributes{
    svg_editor::match_plugin::plugin_id,
};
constexpr svg_editor::plugin::PluginManifest manifest{
    svg_editor::match_plugin::plugin_id, shapes, commands, decorators,
    attributes};

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT const svg_editor::plugin::PluginManifest*
svg_editor_plugin_manifest() {
    return &manifest;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("create match",
                      "create a red-headed match with a yellow body",
                      &svg_editor::match_plugin::create_match)) {
        throw std::runtime_error("could not register create match");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    svg_editor::ir::TypeDescriptor descriptor{
        std::string{svg_editor::match_plugin::match_type}, "svg:g", "match",
        {
            {"head-radius", svg_editor::ir::ValueKind::Length},
            {"body-length", svg_editor::ir::ValueKind::Length},
            {"class", svg_editor::ir::ValueKind::Text},
            {"opacity", svg_editor::ir::ValueKind::Number},
        },
    };
    if (!data.add(svg_editor::interpreter::DataRegistration{
            std::string{svg_editor::match_plugin::plugin_id},
            std::move(descriptor), DataKind::parse("match"),
            &svg_editor::match_plugin::project_match})) {
        throw std::runtime_error("could not register the match type");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    using svg_editor::ir::OperationKind;
    using svg_editor::interpreter::OperationRegistration;
    using svg_editor::interpreter::TypeOperationRegistration;
    std::vector<TypeOperationRegistration> handlers{
        {OperationKind::Move, &svg_editor::match_plugin::operate},
        {OperationKind::Scale, &svg_editor::match_plugin::operate},
        {OperationKind::Delete, &svg_editor::match_plugin::operate},
        {OperationKind::Group, &svg_editor::match_plugin::operate},
        {OperationKind::Ungroup, &svg_editor::match_plugin::operate},
        {OperationKind::AddTo, &svg_editor::match_plugin::operate},
        {OperationKind::Front, &svg_editor::match_plugin::operate},
        {OperationKind::Back, &svg_editor::match_plugin::operate},
        {OperationKind::SetProperty, &svg_editor::match_plugin::operate},
    };
    if (!operations.add(OperationRegistration{
            std::string{svg_editor::match_plugin::plugin_id},
            std::string{svg_editor::match_plugin::match_type},
            std::move(handlers)})) {
        throw std::runtime_error("could not register match operations");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    svg_editor::interpreter::BriefPluginSet& briefs) {
    using svg_editor::interpreter::BriefRegistration;
    if (!briefs.add(BriefRegistration{
            std::string{svg_editor::match_plugin::plugin_id},
            std::string{svg_editor::match_plugin::match_type},
            &svg_editor::match_plugin::brief_match})) {
        throw std::runtime_error("could not register match brief");
    }
    if (!briefs.add(BriefRegistration{
            std::string{svg_editor::match_plugin::plugin_id},
            std::string{"svg:g"},
            &svg_editor::match_plugin::brief_match_anchor})) {
        throw std::runtime_error("could not register match anchor brief");
    }
}
