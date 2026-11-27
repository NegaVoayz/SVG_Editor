#pragma once

#include "Ir.hh"
#include "Operation.hh"

namespace svg_editor::ir {

// Read-command helpers. These deliberately compose ordinary IR reads instead of hiding a
// recursive tree handler behind one operation: handlers remain terminal IR -> Intent
// translations, while the command layer owns recursion and presentation assembly.
Result read_node(ReadFlow& flow, EntityRef node);
Result read_tree(ReadFlow& flow, EntityRef root = EntityRef::root());

}  // namespace svg_editor::ir
