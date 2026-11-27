#pragma once

#include "InterpreterApi.hh"

namespace svg_editor::basic_plugin {

Outcome create_rect_intent(const ir::CreateNode&, NodeRef,
                           interpreter::IntentFlow&);
Outcome create_circle_intent(const ir::CreateNode&, NodeRef,
                             interpreter::IntentFlow&);
Outcome create_ellipse_intent(const ir::CreateNode&, NodeRef,
                              interpreter::IntentFlow&);
Outcome create_line_intent(const ir::CreateNode&, NodeRef,
                           interpreter::IntentFlow&);
Outcome create_polygon_intent(const ir::CreateNode&, NodeRef,
                              interpreter::IntentFlow&);
Outcome create_text_intent(const ir::CreateNode&, NodeRef,
                           interpreter::IntentFlow&);
Outcome create_group_intent(const ir::CreateNode&, NodeRef,
                            interpreter::IntentFlow&);
Outcome create_defs_intent(const ir::CreateNode&, NodeRef,
                           interpreter::IntentFlow&);
Outcome create_symbol_intent(const ir::CreateNode&, NodeRef,
                             interpreter::IntentFlow&);
Outcome create_switch_intent(const ir::CreateNode&, NodeRef,
                             interpreter::IntentFlow&);
Outcome create_span_intent(const ir::CreateNode&, NodeRef,
                           interpreter::IntentFlow&);
Outcome create_text_path_intent(const ir::CreateNode&, NodeRef,
                                interpreter::IntentFlow&);

}  // namespace svg_editor::basic_plugin
