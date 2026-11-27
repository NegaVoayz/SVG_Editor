#include <array>
#include <cstdint>
#include <generator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BasicCreate.hh"
#include "BasicData.hh"
#include "BasicSet.hh"
#include "BasicTypes.hh"
#include "Brief.hh"
#include "Plugin.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::basic_plugin;
using namespace svg_editor::interpreter;

constexpr std::string_view plugin_id = "svg-editor.basic";

struct CreateCommand {
    std::string_view phrase;
    std::string_view help;
    UserWriteFn execute;
};

constexpr std::array<CreateCommand, 7> create_commands{{
    {"create rect", "create a rectangle", &create_rect},
    {"create circle", "create a circle", &create_circle},
    {"create ellipse", "create an ellipse", &create_ellipse},
    {"create line", "create a line", &create_line},
    {"create polygon", "create a polygon", &create_polygon},
    {"create text", "create a text element", &create_text},
    {"create g", "create a group backed by an SVG g element", &create_group},
}};

std::vector<TypeOperationRegistration> handlers() {
    return {
        {ir::OperationKind::Move, &operate},
        {ir::OperationKind::Scale, &operate},
        {ir::OperationKind::Delete, &operate},
        {ir::OperationKind::Group, &operate},
        {ir::OperationKind::Ungroup, &operate},
        {ir::OperationKind::AddTo, &operate},
        {ir::OperationKind::Front, &operate},
        {ir::OperationKind::Back, &operate},
        {ir::OperationKind::SetProperty, &operate},
    };
}

std::generator<std::string> brief(const ir::Entity& entity,
                                 ReadIntentFlow&) {
    co_yield ir::entity_details(entity);
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    for (const CreateCommand& command : create_commands) {
        if (!commands.add(std::string{command.phrase},
                          std::string{command.help}, command.execute)) {
            throw std::runtime_error(
                "could not register SVG command " +
                std::string{command.phrase});
        }
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(DataPluginSet& data) {
    register_data(data);
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    OperationPluginSet& operations) {
    std::array<std::string_view, 13> types{
        svg_type.id,   rect_type.id,   circle_type.id,  ellipse_type.id,
        line_type.id, polygon_type.id, text_type.id,    group_type.id,
        defs_type.id, symbol_type.id, switch_type.id,   tspan_type.id,
        text_path_type.id,
    };
    for (const std::string_view type : types) {
        if (!operations.add(OperationRegistration{
                std::string{plugin_id}, std::string{type}, handlers()})) {
            throw std::runtime_error(
                "could not register SVG operations for " +
                std::string{type});
        }
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    BriefPluginSet& briefs) {
    std::array<std::string_view, 13> types{
        svg_type.id,   rect_type.id,   circle_type.id,  ellipse_type.id,
        line_type.id, polygon_type.id, text_type.id,    group_type.id,
        defs_type.id, symbol_type.id, switch_type.id,   tspan_type.id,
        text_path_type.id,
    };
    for (const std::string_view type : types) {
        if (!briefs.add(BriefRegistration{
                std::string{plugin_id}, std::string{type}, &brief})) {
            throw std::runtime_error("could not register SVG brief for " +
                                     std::string{type});
        }
    }
}
