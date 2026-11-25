#pragma once

#include "Syntax.hh"

// The reader of `set`. It only checks the command shape and forwards the property tag and
// value; the interpreter resolves the target and the target plugin or core translator
// decides what the value means.
Request parse_set(const Words& words);
