#include "BoxCommon.hh"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Plugin.hh"

namespace {

constexpr std::array shapes{
    std::string_view{"box"},
};
constexpr std::array commands{
    std::string_view{"create box"},
};
constexpr std::array decorators{
    svg_editor::box_plugin::plugin_id,
};
constexpr std::array attributes{
    svg_editor::box_plugin::plugin_id,
};
constexpr svg_editor::plugin::PluginManifest manifest{
    svg_editor::box_plugin::plugin_id, shapes, commands, decorators, attributes};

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
    if (!commands.add("create box",
                      "create a box backed by a group, rect and text",
                      &svg_editor::box_plugin::create_box)) {
        throw std::runtime_error("could not register create box");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    svg_editor::ir::TypeDescriptor descriptor{
        std::string{svg_editor::box_plugin::box_type}, "svg:g", "box",
        {
            {"x", svg_editor::ir::ValueKind::Length},
            {"y", svg_editor::ir::ValueKind::Length},
            {"w", svg_editor::ir::ValueKind::Length},
            {"width", svg_editor::ir::ValueKind::Length},
            {"h", svg_editor::ir::ValueKind::Length},
            {"height", svg_editor::ir::ValueKind::Length},
            {"label", svg_editor::ir::ValueKind::Text},
            {"text", svg_editor::ir::ValueKind::Text},
            {"fill", svg_editor::ir::ValueKind::Paint},
            {"class", svg_editor::ir::ValueKind::Text},
            {"opacity", svg_editor::ir::ValueKind::Number},
            {"transform", svg_editor::ir::ValueKind::Transform},
            {"stroke", svg_editor::ir::ValueKind::Paint},
            {"stroke-width", svg_editor::ir::ValueKind::Length},
        },
    };
    if (!data.add(svg_editor::interpreter::DataRegistration{
            std::string{svg_editor::box_plugin::plugin_id}, std::move(descriptor),
            DataKind::parse("box"),
            &svg_editor::box_plugin::project_box})) {
        throw std::runtime_error("could not register the box type");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    using svg_editor::ir::OperationKind;
    using svg_editor::interpreter::OperationRegistration;
    using svg_editor::interpreter::TypeOperationRegistration;
    std::vector<TypeOperationRegistration> handlers{
        {OperationKind::Move, &svg_editor::box_plugin::operate},
        {OperationKind::Scale, &svg_editor::box_plugin::operate},
        {OperationKind::Delete, &svg_editor::box_plugin::operate},
        {OperationKind::Group, &svg_editor::box_plugin::operate},
        {OperationKind::Ungroup, &svg_editor::box_plugin::operate},
        {OperationKind::AddTo, &svg_editor::box_plugin::operate},
        {OperationKind::Front, &svg_editor::box_plugin::operate},
        {OperationKind::Back, &svg_editor::box_plugin::operate},
        {OperationKind::SetProperty, &svg_editor::box_plugin::operate},
    };
    if (!operations.add(OperationRegistration{
            std::string{svg_editor::box_plugin::plugin_id},
            std::string{svg_editor::box_plugin::box_type},
            std::move(handlers)})) {
        throw std::runtime_error("could not register box operations");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    svg_editor::interpreter::BriefPluginSet& briefs) {
    using svg_editor::interpreter::BriefRegistration;
    if (!briefs.add(BriefRegistration{
            std::string{svg_editor::box_plugin::plugin_id},
            std::string{svg_editor::box_plugin::box_type},
            &svg_editor::box_plugin::brief_box})) {
        throw std::runtime_error("could not register box brief");
    }
    if (!briefs.add(BriefRegistration{
            std::string{svg_editor::box_plugin::plugin_id},
            std::string{"svg:g"},
            &svg_editor::box_plugin::brief_box_anchor})) {
        throw std::runtime_error("could not register box anchor brief");
    }
}
