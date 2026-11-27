#pragma once

#include <string_view>

#include "InterpreterApi.hh"

namespace svg_editor::basic_plugin {

const ir::TypeDescriptor* descriptor_of(std::string_view type);
bool field_allowed(std::string_view type, std::string_view field);
void register_data(interpreter::DataPluginSet& data);

}  // namespace svg_editor::basic_plugin
