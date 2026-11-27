#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Event.hh"
#include "Intent.hh"
#include "Operation.hh"
#include "Refusal.hh"

namespace svg_editor::interpreter::detail {

[[nodiscard]] std::string_view operation_name(ir::OperationKind kind);
[[nodiscard]] std::string quote_if_needed(std::string_view text);
[[nodiscard]] std::string quoted(std::string_view text);
[[nodiscard]] std::string node_label(const event::NodeName& name);
[[nodiscard]] std::string element_label(const event::NodeName& name);
[[nodiscard]] std::vector<NodeRef> all_refs(const Intent& intent);
[[nodiscard]] std::optional<event::EditEvent> edit_event_of(const Event& event);
[[nodiscard]] std::string edit_event_summary(const event::EditEvent& event);
[[nodiscard]] std::string_view refusal_code(const Refusal& refusal);
[[nodiscard]] std::string refusal_message(const Refusal& refusal);
[[nodiscard]] std::string refusal_plugin(const Refusal& refusal);
[[nodiscard]] std::string event_summary(const Event& event);

}  // namespace svg_editor::interpreter::detail
