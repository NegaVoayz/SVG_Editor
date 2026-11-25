#pragma once

#include <span>

#include "Syntax.hh"

// The vocabulary of the front end, and the only place a verb is written down: the source
// next to this header holds one reader per verb, and the first word of a line is what picks
// one out of it.
std::span<const Verb> verbs();

// The built-in table wins over plugin registration. The CLI uses this before asking a
// loaded DLL, so a plugin can never replace a basic command.
const Verb* find_verb(std::string_view name);
