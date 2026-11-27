#pragma once

#include <string>
#include <variant>

#include "BasicType.hh"

// How an instruction names a node, and what that name turns out to be. Both directions of
// the pipeline ask this question - the Editor writes to the node a reference names and the
// Planner reads it - so the answer is written once, next to the vocabulary that defines
// what a reference is. What to do about "nothing" is not written here: the Editor refuses
// the edit, and the Planner reports the miss.

// The three ways to name one: the root, a handle, or an SVG id.
struct RootRef {};
struct HandleRef { Id id; };
struct SvgIdRef { std::string name; };
using NodeRef = std::variant<RootRef, HandleRef, SvgIdRef>;
