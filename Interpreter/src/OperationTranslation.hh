#pragma once

#include <optional>

#include "Intent.hh"
#include "Operation.hh"

namespace svg_editor::interpreter::detail {

std::optional<Intent> translate_operation(const ir::Operation& operation);

}  // namespace svg_editor::interpreter::detail
