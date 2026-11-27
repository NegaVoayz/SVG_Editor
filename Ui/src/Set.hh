#pragma once

#include "Syntax.hh"

// The reader of `set`. It only checks the command shape and forwards the property tag and
// value; the interpreter resolves the target and invokes its type-specific handler,
// which decides what the value means.
Request parse_set(const Words& words);
