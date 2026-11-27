#include "Presentation.hh"

#include <string>
#include <string_view>
#include <variant>

#include "BasicType.hh"
#include "Visitor.hh"

namespace svg_editor::interpreter::detail {

std::string element_count_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " element" : " elements");
}

std::string element_count_suffix(std::size_t count) {
    return " (" + element_count_text(count) + ")";
}

std::string canvas_size_text(const MaybeLengthPercentage& width_value,
                             const MaybeLengthPercentage& height_value) {
    const std::optional<LengthPercentage> width =
        present_length_percentage(width_value);
    const std::optional<LengthPercentage> height =
        present_length_percentage(height_value);
    if (width && height && std::holds_alternative<Length>(*width) &&
        std::holds_alternative<Length>(*height) &&
        std::get<Length>(*width).unit == std::get<Length>(*height).unit) {
        const Length& w = std::get<Length>(*width);
        const Length& h = std::get<Length>(*height);
        return number_text(w.value) + "x" + number_text(h.value) +
               std::string{unit_text(w.unit)};
    }
    return (width ? to_text(*width) : std::string{"unset"}) + " x " +
           (height ? to_text(*height) : std::string{"unset"});
}


std::string edit_event_summary(const event::EditEvent& event) {
    return std::visit(
        Overload{
            [](const event::Created& value) {
                std::string message = node_label(value.node) + " created";
                if (value.parent_named) {
                    message += " in " + node_label(value.parent);
                }
                return message;
            },
            [](const event::Deleted& value) {
                std::string message = node_label(value.node) + " deleted";
                if (value.descendants != 0) {
                    message += element_count_suffix(value.descendants);
                }
                return message;
            },
            [](const event::Moved& value) {
                std::string message =
                    node_label(value.node) + " moved by (" + to_text(value.dx) +
                    ", " + to_text(value.dy) + ")";
                if (value.mode == EditMode::Cascade) {
                    message += element_count_suffix(value.nodes);
                }
                return message;
            },
            [](const event::Scaled& value) {
                std::string message = node_label(value.node) + " scaled by " +
                                      number_text(value.factor);
                if (value.mode == EditMode::Cascade) {
                    message += element_count_suffix(value.nodes);
                }
                return message;
            },
            [](const event::AddedTo& value) {
                return node_label(value.node) + " moved to the end of " +
                       node_label(value.parent);
            },
            [](const event::MovedToFront& value) {
                return node_label(value.node) + " moved to the front of " +
                       node_label(value.parent);
            },
            [](const event::MovedToBack& value) {
                return node_label(value.node) + " moved to the back of " +
                       node_label(value.parent);
            },
            [](const event::Grouped& value) {
                return node_label(value.node) + " created" +
                       element_count_suffix(value.members);
            },
            [](const event::Ungrouped& value) {
                return node_label(value.erased) + " ungrouped into " +
                       node_label(value.parent) +
                       element_count_suffix(value.members);
            },
            [](const event::AttributeSet& value) {
                return node_label(value.node) + " updated: " +
                       quote_if_needed(value.attribute) + "=" +
                       quote_if_needed(value.value);
            },
            [](const event::ContentSet& value) {
                return node_label(value.node) + " updated: text=" +
                       quoted(value.content);
            },
            [](const event::CanvasSet& value) {
                const std::optional<LengthPercentage> width =
                    present_length_percentage(value.width);
                const std::optional<LengthPercentage> height =
                    present_length_percentage(value.height);
                return "the canvas is now " +
                       (width ? to_text(*width) : std::string{"unset"}) +
                       " x " +
                       (height ? to_text(*height) : std::string{"unset"}) +
                       ", and the history starts from here";
            },
            [](const event::NothingMoved&) {
                return std::string{"the offset is zero, nothing moved"};
            },
            [](const event::AlreadyFront& value) {
                return node_label(value.node) + " is already in front";
            },
            [](const event::AlreadyBack& value) {
                return node_label(value.node) + " is already at the back";
            },
            [](const event::Initialized& value) {
                return "canvas " + canvas_size_text(value.width, value.height) +
                       " created";
            },
            [](const event::Opened& value) {
                std::string message =
                    "read " + quote_if_needed(value.path) + " (" +
                    element_count_text(value.elements) + ")";
                for (const AssignedId& assigned : value.assigned_ids) {
                    if (assigned.original_id.empty()) {
                        message += "\nwarning: assigned id " +
                                   quote_if_needed(assigned.id) +
                                   " to unnamed <" + assigned.element + ">";
                    } else {
                        message += "\nwarning: id " +
                                   quoted(assigned.original_id) +
                                   " is reserved for the root, renamed <" +
                                   assigned.element + "> to " +
                                   quote_if_needed(assigned.id);
                    }
                }
                return message;
            },
            [](const event::Saved& value) {
                return "saved to " + quote_if_needed(value.path) + " (" +
                       element_count_text(value.elements) + ")";
            },
            [](const event::PluginTransaction& value) { return value.summary; },
        },
        event);
}

std::string event_summary(const Event& event) {
    return std::visit(
        Overload{
            [](const event::Undone& value) {
                std::string message =
                    value.original
                        ? "undo: " + edit_event_summary(*value.original)
                        : "undone, at " + std::to_string(value.position) +
                              " of " + std::to_string(value.depth) + " edits";
                return message + " (HEAD " +
                       std::to_string(value.checkout) + ")";
            },
            [](const event::Redone& value) {
                std::string message =
                    value.original
                        ? "redo: " + edit_event_summary(*value.original)
                        : "redone, at " + std::to_string(value.position) +
                              " of " + std::to_string(value.depth) + " edits";
                return message + " (HEAD " +
                       std::to_string(value.checkout) + ")";
            },
            [](const event::CheckedOut& value) {
                std::string message =
                    "checked out " + std::to_string(value.commit);
                if (value.no_effect) message += " (no effect)";
                return message;
            },
            [](const auto& value) {
                return edit_event_summary(event::EditEvent{value});
            },
        },
        event);
}

}  // namespace svg_editor::interpreter::detail