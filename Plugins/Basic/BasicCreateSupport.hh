#pragma once

#include "BasicCreate.hh"
#include "BasicTypes.hh"

namespace svg_editor::basic_plugin::detail {

interpreter::CommandResult create_fixed(
    const TypeSpec& spec, interpreter::ParsedCommandView command,
    ir::Flow& flow);

interpreter::CommandResult create_polygon_plan(
    interpreter::ParsedCommandView command, ir::Flow& flow);

}  // namespace svg_editor::basic_plugin::detail
