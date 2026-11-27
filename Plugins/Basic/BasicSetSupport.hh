#pragma once

#include <optional>

#include "InterpreterApi.hh"

namespace svg_editor::basic_plugin {

std::optional<TreeIntent> structural_intent(const ir::Operation& operation);

}  // namespace svg_editor::basic_plugin
