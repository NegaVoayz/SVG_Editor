#include "BasicCreate.hh"

#include "BasicCreateSupport.hh"
#include "BasicTypes.hh"

namespace svg_editor::basic_plugin {

interpreter::CommandResult create_rect(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_fixed(rect_type, command, flow);
}

interpreter::CommandResult create_circle(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_fixed(circle_type, command, flow);
}

interpreter::CommandResult create_ellipse(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_fixed(ellipse_type, command, flow);
}

interpreter::CommandResult create_line(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_fixed(line_type, command, flow);
}

interpreter::CommandResult create_polygon(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_polygon_plan(command, flow);
}

interpreter::CommandResult create_text(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_fixed(text_type, command, flow);
}

interpreter::CommandResult create_group(
    interpreter::ParsedCommandView command, ir::Flow& flow,
    interpreter::IntentFlow&) {
    return detail::create_fixed(group_type, command, flow);
}

}  // namespace svg_editor::basic_plugin
