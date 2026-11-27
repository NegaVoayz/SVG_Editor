#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "../Common/CompositeSupport.hh"

namespace svg_editor::match_plugin {

inline constexpr std::string_view plugin_id = "svg-editor.match";
inline constexpr std::string_view match_type = "svg-editor.match";

struct MatchCreate {
    std::string id;
    LengthPercentage x;
    LengthPercentage y;
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
};

inline LengthPercentage user_length(float value) {
    return Length{value, Length::Unit::UserUnit};
}

inline std::string head_id(std::string_view id) {
    return std::string{id} + "-head";
}

inline std::string body_id(std::string_view id) {
    return std::string{id} + "-body";
}

std::generator<std::string> brief_match(const ir::Entity& entity,
                                       interpreter::ReadIntentFlow& flow);
std::generator<std::string> brief_match_anchor(const ir::Entity& entity,
                                               interpreter::ReadIntentFlow& flow);
std::expected<interpreter::ProjectedEntity, ir::Failure> project_match(
    ir::EntityRef anchor, interpreter::ReadIntentFlow& flow);
interpreter::CommandResult create_match(interpreter::ParsedCommandView command,
                                        ir::Flow& flow,
                                        interpreter::IntentFlow& intents);
ir::Result operate(ir::OperationKind kind, const ir::Operation& operation,
                   const interpreter::TargetContext& target,
                   interpreter::IntentFlow& intents);

}  // namespace svg_editor::match_plugin
