#include "BasicCreateIntents.hh"

#include <optional>
#include <string>
#include <utility>

namespace svg_editor::basic_plugin {

namespace {

LengthPercentage zero_length() {
    return Length{0.0F, Length::Unit::UserUnit};
}

}  // namespace

Outcome create_rect_intent(const ir::CreateNode& value, NodeRef parent,
                           interpreter::IntentFlow& intents) {
    return intents.execute(CreateRect{
        value.id, zero_length(), zero_length(), zero_length(), zero_length(),
        std::nullopt, std::move(parent), value.parent_named});
}

Outcome create_circle_intent(const ir::CreateNode& value, NodeRef parent,
                             interpreter::IntentFlow& intents) {
    return intents.execute(CreateCircle{
        value.id, zero_length(), zero_length(), zero_length(), std::nullopt,
        std::move(parent), value.parent_named});
}

Outcome create_ellipse_intent(const ir::CreateNode& value, NodeRef parent,
                              interpreter::IntentFlow& intents) {
    return intents.execute(CreateEllipse{
        value.id, zero_length(), zero_length(), zero_length(), zero_length(),
        std::nullopt, std::move(parent), value.parent_named});
}

Outcome create_line_intent(const ir::CreateNode& value, NodeRef parent,
                           interpreter::IntentFlow& intents) {
    return intents.execute(CreateLine{
        value.id, zero_length(), zero_length(), zero_length(), zero_length(),
        std::nullopt, std::move(parent), value.parent_named});
}

Outcome create_polygon_intent(const ir::CreateNode& value, NodeRef parent,
                              interpreter::IntentFlow& intents) {
    return intents.execute(CreatePolygon{
        value.id, {}, std::nullopt, std::move(parent), value.parent_named});
}

Outcome create_text_intent(const ir::CreateNode& value, NodeRef parent,
                           interpreter::IntentFlow& intents) {
    return intents.execute(CreateText{
        value.id, zero_length(), zero_length(), std::string{},
        std::move(parent), value.parent_named});
}

Outcome create_group_intent(const ir::CreateNode& value, NodeRef parent,
                            interpreter::IntentFlow& intents) {
    return intents.execute(
        CreateGroup{value.id, std::move(parent), value.parent_named});
}

Outcome create_defs_intent(const ir::CreateNode& value, NodeRef parent,
                           interpreter::IntentFlow& intents) {
    return intents.execute(CreateContainer{
        value.id, Container::Defs{}, std::move(parent), value.parent_named});
}

Outcome create_symbol_intent(const ir::CreateNode& value, NodeRef parent,
                             interpreter::IntentFlow& intents) {
    return intents.execute(CreateContainer{
        value.id, Container::Symbol{}, std::move(parent), value.parent_named});
}

Outcome create_switch_intent(const ir::CreateNode& value, NodeRef parent,
                             interpreter::IntentFlow& intents) {
    return intents.execute(CreateContainer{
        value.id, Container::Switch{}, std::move(parent), value.parent_named});
}

Outcome create_span_intent(const ir::CreateNode& value, NodeRef parent,
                           interpreter::IntentFlow& intents) {
    return intents.execute(CreateTextContainer{
        value.id, Text::Span{}, std::move(parent), value.parent_named});
}

Outcome create_text_path_intent(const ir::CreateNode& value, NodeRef parent,
                                interpreter::IntentFlow& intents) {
    return intents.execute(CreateTextContainer{
        value.id, Text::Path{}, std::move(parent), value.parent_named});
}

}  // namespace svg_editor::basic_plugin
