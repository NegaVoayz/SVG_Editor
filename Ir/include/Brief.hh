#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Ir.hh"

namespace svg_editor::ir {

// Text fragments shared by the interpreter and its brief contributors. The spelling is
// the front-end display language, but it lives below Ui so every source contribution is
// joined before a view reaches the front end.
std::string escape_for_display(std::string_view text);
std::string quote_if_needed(std::string_view text);
std::string quoted(std::string_view text);
std::string property_display_text(const Property& property);
std::vector<Property> display_properties(const Entity& entity);
std::string entity_name(const Entity& entity);
std::string entity_details(const Entity& entity);
std::string entity_brief(const Entity& entity);

}  // namespace svg_editor::ir
