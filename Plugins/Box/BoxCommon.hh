#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "../Common/CompositeSupport.hh"

namespace svg_editor::box_plugin {

inline constexpr std::string_view plugin_id = "svg-editor.box";
inline constexpr std::string_view box_type = "svg-editor.box";

struct BoxCreate {
    std::string id;
    LengthPercentage x;
    LengthPercentage y;
    LengthPercentage width;
    LengthPercentage height;
    std::string label;
    std::optional<Color> fill;
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
};

inline std::string group_id(std::string_view anchor) {
    return std::string{anchor};
}

inline std::string rect_id(std::string_view anchor) {
    return std::string{anchor} + "-rect";
}

inline std::string label_id(std::string_view anchor) {
    return std::string{anchor} + "-label";
}

std::generator<std::string> brief_box(const ir::Entity& entity,
                                     interpreter::ReadIntentFlow& flow);
std::generator<std::string> brief_box_anchor(const ir::Entity& entity,
                                             interpreter::ReadIntentFlow& flow);
std::expected<interpreter::ProjectedEntity, ir::Failure> project_box(
    ir::EntityRef anchor, interpreter::ReadIntentFlow& flow);
interpreter::CommandResult create_box(interpreter::ParsedCommandView command,
                                      ir::Flow& flow,
                                      interpreter::IntentFlow& intents);
ir::Result operate(ir::OperationKind kind, const ir::Operation& operation,
                   const interpreter::TargetContext& target,
                   interpreter::IntentFlow& intents);

}  // namespace svg_editor::box_plugin
