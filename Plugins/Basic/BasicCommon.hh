#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "InterpreterApi.hh"

namespace svg_editor::basic_plugin {

ir::Result success(std::string summary);
ir::Result failure(std::string code, std::string message,
                   std::string owner = "svg-editor.basic");
std::optional<ir::Result> execute(ir::Flow& flow, ir::Operation operation);
std::optional<ir::Result> write(ir::Flow& flow, std::string node,
                                std::string name, ir::Value value);
std::optional<ir::Result> execute_sequence(
    ir::Flow& flow, const std::vector<ir::Operation>& operations);
std::string quoted_if_needed(std::string_view text);

}  // namespace svg_editor::basic_plugin
