#pragma once

#include "InterpreterApi.hh"

namespace svg_editor::basic_plugin {

interpreter::CommandResult create_rect(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);
interpreter::CommandResult create_circle(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);
interpreter::CommandResult create_ellipse(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);
interpreter::CommandResult create_line(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);
interpreter::CommandResult create_polygon(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);
interpreter::CommandResult create_text(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);
interpreter::CommandResult create_group(
    interpreter::ParsedCommandView, ir::Flow&, interpreter::IntentFlow&);

}  // namespace svg_editor::basic_plugin
