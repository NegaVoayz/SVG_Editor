#pragma once

#include "Plugin.hh"

namespace fixture_commands {

svg_editor::plugin::CommandResult say(
    svg_editor::plugin::ParsedCommandView command, svg_editor::ir::Flow& flow,
    svg_editor::interpreter::IntentFlow& intents);

}  // namespace fixture_commands
