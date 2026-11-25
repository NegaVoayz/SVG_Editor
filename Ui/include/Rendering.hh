#pragma once

#include <string>

#include "Interpreter.hh"
#include "Ir.hh"

// The frontend renders IR only. Backend events, refusals and element payloads are
// translated by the interpreter before they reach these functions.
std::string render(const svg_editor::ir::TreeView& view);
std::string render(const svg_editor::ir::NodeView& view);
std::string render(const svg_editor::ir::HistoryView& view);
std::string render(const svg_editor::ir::ZoomView& view);
std::string render(const svg_editor::ir::TextValue& view);
std::string render(const svg_editor::ir::Report& report);
std::string render(const svg_editor::ir::Failure& failure);
std::string render(const svg_editor::interpreter::Result& result);
