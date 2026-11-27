#pragma once

#include "InterpreterApi.hh"

namespace svg_editor::basic_plugin {

ir::Result operate(ir::OperationKind kind, const ir::Operation& operation,
                   const interpreter::TargetContext& target,
                   interpreter::IntentFlow& intents);

}  // namespace svg_editor::basic_plugin
