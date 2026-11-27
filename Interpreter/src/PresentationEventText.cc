#include "Presentation.hh"

#include <cstddef>
#include <optional>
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

namespace {

const Length* length_of(const std::optional<LengthPercentage>& value) {
    return value ? std::get_if<Length>(&*value) : nullptr;
}

bool shared_unit(const std::optional<LengthPercentage>& width,
                 const std::optional<LengthPercentage>& height) {
    const Length* w = length_of(width);
    const Length* h = length_of(height);
    return w != nullptr && h != nullptr && w->unit == h->unit;
}

std::string unset_or_text(const std::optional<LengthPercentage>& value) {
    return value ? to_text(*value) : std::string{"unset"};
}

std::string shared_size_text(const LengthPercentage& width,
                             const LengthPercentage& height) {
    const Length& w = std::get<Length>(width);
    const Length& h = std::get<Length>(height);
    return number_text(w.value) + "x" + number_text(h.value) +
           std::string{unit_text(w.unit)};
}

std::string separate_size_text(const std::optional<LengthPercentage>& width,
                               const std::optional<LengthPercentage>& height) {
    return unset_or_text(width) + " x " + unset_or_text(height);
}

}  // namespace

std::string canvas_size_text(const MaybeLengthPercentage& width_value,
                             const MaybeLengthPercentage& height_value) {
    const std::optional<LengthPercentage> width =
        present_length_percentage(width_value);
    const std::optional<LengthPercentage> height =
        present_length_percentage(height_value);
    return shared_unit(width, height) ? shared_size_text(*width, *height)
                                      : separate_size_text(width, height);
}

namespace {

std::string created_text(const event::Created& value) {
    std::string message = node_label(value.node) + " created";
    if (value.parent_named) message += " in " + node_label(value.parent);
    return message;
}

std::string deleted_text(const event::Deleted& value) {
    std::string message = node_label(value.node) + " deleted";
    if (value.descendants != 0) {
        message += element_count_suffix(value.descendants);
    }
    return message;
}

std::string moved_text(const event::Moved& value) {
    std::string message =
        node_label(value.node) + " moved by (" + to_text(value.dx) + ", " +
        to_text(value.dy) + ")";
    if (value.mode == EditMode::Cascade) {
        message += element_count_suffix(value.nodes);
    }
    return message;
}

std::string scaled_text(const event::Scaled& value) {
    std::string message = node_label(value.node) + " scaled by " +
                          number_text(value.factor);
    if (value.mode == EditMode::Cascade) {
        message += element_count_suffix(value.nodes);
    }
    return message;
}

std::string added_to_text(const event::AddedTo& value) {
    return node_label(value.node) + " moved to the end of " +
           node_label(value.parent);
}

std::string moved_to_front_text(const event::MovedToFront& value) {
    return node_label(value.node) + " moved to the front of " +
           node_label(value.parent);
}

std::string moved_to_back_text(const event::MovedToBack& value) {
    return node_label(value.node) + " moved to the back of " +
           node_label(value.parent);
}

std::string grouped_text(const event::Grouped& value) {
    return node_label(value.node) + " created" +
           element_count_suffix(value.members);
}

std::string ungrouped_text(const event::Ungrouped& value) {
    return node_label(value.erased) + " ungrouped into " +
           node_label(value.parent) + element_count_suffix(value.members);
}

std::string attribute_set_text(const event::AttributeSet& value) {
    return node_label(value.node) + " updated: " +
           quote_if_needed(value.attribute) + "=" + quote_if_needed(value.value);
}

std::string content_set_text(const event::ContentSet& value) {
    return node_label(value.node) + " updated: text=" + quoted(value.content);
}

std::string canvas_set_text(const event::CanvasSet& value) {
    const std::optional<LengthPercentage> width =
        present_length_percentage(value.width);
    const std::optional<LengthPercentage> height =
        present_length_percentage(value.height);
    return "the canvas is now " + unset_or_text(width) + " x " +
           unset_or_text(height) + ", and the history starts from here";
}

std::string nothing_moved_text(const event::NothingMoved&) {
    return std::string{"the offset is zero, nothing moved"};
}

std::string already_front_text(const event::AlreadyFront& value) {
    return node_label(value.node) + " is already in front";
}

std::string already_back_text(const event::AlreadyBack& value) {
    return node_label(value.node) + " is already at the back";
}

std::string initialized_text(const event::Initialized& value) {
    return "canvas " + canvas_size_text(value.width, value.height) + " created";
}

std::string assigned_id_warning(const AssignedId& assigned) {
    if (assigned.original_id.empty()) {
        return "\nwarning: assigned id " + quote_if_needed(assigned.id) +
               " to unnamed <" + assigned.element + ">";
    }
    return "\nwarning: id " + quoted(assigned.original_id) +
           " is reserved for the root, renamed <" + assigned.element +
           "> to " + quote_if_needed(assigned.id);
}

std::string opened_text(const event::Opened& value) {
    std::string message = "read " + quote_if_needed(value.path) + " (" +
                          element_count_text(value.elements) + ")";
    for (const AssignedId& assigned : value.assigned_ids) {
        message += assigned_id_warning(assigned);
    }
    return message;
}

std::string saved_text(const event::Saved& value) {
    return "saved to " + quote_if_needed(value.path) + " (" +
           element_count_text(value.elements) + ")";
}

std::string plugin_transaction_text(const event::PluginTransaction& value) {
    return value.summary;
}

}  // namespace

std::string edit_event_summary(const event::EditEvent& event) {
    return std::visit(
        Overload{
            [](const event::Created& value) { return created_text(value); },
            [](const event::Deleted& value) { return deleted_text(value); },
            [](const event::Moved& value) { return moved_text(value); },
            [](const event::Scaled& value) { return scaled_text(value); },
            [](const event::AddedTo& value) { return added_to_text(value); },
            [](const event::MovedToFront& value) {
                return moved_to_front_text(value);
            },
            [](const event::MovedToBack& value) {
                return moved_to_back_text(value);
            },
            [](const event::Grouped& value) { return grouped_text(value); },
            [](const event::Ungrouped& value) { return ungrouped_text(value); },
            [](const event::AttributeSet& value) {
                return attribute_set_text(value);
            },
            [](const event::ContentSet& value) {
                return content_set_text(value);
            },
            [](const event::CanvasSet& value) { return canvas_set_text(value); },
            [](const event::NothingMoved& value) {
                return nothing_moved_text(value);
            },
            [](const event::AlreadyFront& value) {
                return already_front_text(value);
            },
            [](const event::AlreadyBack& value) {
                return already_back_text(value);
            },
            [](const event::Initialized& value) {
                return initialized_text(value);
            },
            [](const event::Opened& value) { return opened_text(value); },
            [](const event::Saved& value) { return saved_text(value); },
            [](const event::PluginTransaction& value) {
                return plugin_transaction_text(value);
            },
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
