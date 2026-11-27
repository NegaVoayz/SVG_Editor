#include "Presentation.hh"

#include <array>
#include <string>
#include <variant>

#include "BasicType.hh"
#include "Visitor.hh"

namespace svg_editor::interpreter::detail {

static std::string escape_for_display(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        if (character == '"' || character == '\\') escaped.push_back('\\');
        escaped.push_back(character);
    }
    return escaped;
}

std::string quote_if_needed(std::string_view text) {
    if (!text.empty() &&
        text.find_first_of(" \t\r\n\"\\") == std::string_view::npos) {
        return std::string{text};
    }
    return "\"" + escape_for_display(text) + "\"";
}

std::string quoted(std::string_view text) {
    return "\"" + escape_for_display(text) + "\"";
}

std::string node_label(const event::NodeName& name) {
    std::string label{name.element};
    if (!name.svg_id.empty()) label += "#" + quote_if_needed(name.svg_id);
    return label;
}

std::string element_label(const event::NodeName& name) {
    return node_label(name);
}


std::string_view operation_name(ir::OperationKind kind) {
    static constexpr std::array<std::string_view, 25> names{
        "init",          "read",       "save",       "canvas",
        "show children", "history",    "undo",       "redo",
        "checkout",      "create node", "show",      "read property",
        "write property", "set",       "move",       "scale",
        "delete",        "ungroup",    "front",      "back",
        "addto",         "group",      "has changed", "brief",
        "dir",
    };
    const auto index = static_cast<std::size_t>(kind);
    return index < names.size() ? names[index] : std::string_view{"operation"};
}

std::vector<NodeRef> all_refs(const Intent& intent) {
    std::vector<NodeRef> refs;
    struct Collect {
        std::vector<NodeRef>& refs;

        void node(NodeRef value) { refs.push_back(value); }
        void operator()(const Create& value) {
            std::visit([this](const auto& create) { node(create.parent); },
                       value);
        }
        void operator()(const Set& value) {
            std::visit([this](const auto& set) { node(set.node); }, value);
        }
        void operator()(const Delete& value) { node(value.node); }
        void operator()(const Move& value) { node(value.node); }
        void operator()(const ScaleBy& value) { node(value.node); }
        void operator()(const Group& value) {
            refs.insert(refs.end(), value.nodes.begin(), value.nodes.end());
        }
        void operator()(const Ungroup& value) { node(value.node); }
        void operator()(const AddTo& value) {
            node(value.parent);
            node(value.node);
        }
        void operator()(const Front& value) { node(value.node); }
        void operator()(const Back& value) { node(value.node); }
        void operator()(const SetModelKind& value) { node(value.node); }
        void operator()(const ShowChildren& value) { node(value.node); }
        void operator()(const Show& value) { node(value.node); }
        void operator()(const HasChanged& value) { node(value.node); }
        void operator()(const Undo&) {}
        void operator()(const Redo&) {}
        void operator()(const Checkout&) {}
        void operator()(const SetCanvas&) {}
        void operator()(const Init&) {}
        void operator()(const ShowHistory&) {}
        void operator()(const Read&) {}
        void operator()(const Save&) {}
        void operator()(const ListDirectory&) {}
    } collector{refs};
    std::visit(collector, intent);
    return refs;
}

std::optional<event::EditEvent> edit_event_of(const Event& event) {
    struct Convert {
        std::optional<event::EditEvent> edit(const event::EditEvent& value) const {
            return value;
        }
        std::optional<event::EditEvent> operator()(
            const event::Created& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Deleted& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Moved& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Scaled& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::AddedTo& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::MovedToFront& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::MovedToBack& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Grouped& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Ungrouped& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::AttributeSet& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::ContentSet& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::CanvasSet& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::NothingMoved& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::AlreadyFront& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::AlreadyBack& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Initialized& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Opened& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Saved& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::PluginTransaction& value) const { return edit(value); }
        std::optional<event::EditEvent> operator()(
            const event::Undone&) const { return std::nullopt; }
        std::optional<event::EditEvent> operator()(
            const event::Redone&) const { return std::nullopt; }
        std::optional<event::EditEvent> operator()(
            const event::CheckedOut&) const { return std::nullopt; }
    };
    return std::visit(Convert{}, event);
}

}  // namespace svg_editor::interpreter::detail
