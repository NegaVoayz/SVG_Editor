#pragma once

#include "BasicCommon.hh"

namespace svg_editor::basic_plugin {

ir::Result operate_structure(const ir::Operation& operation,
                             interpreter::IntentFlow& intents);

}  // namespace svg_editor::basic_plugin
