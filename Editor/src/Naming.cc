#include "ElementName.hh"
#include "Naming.hh"

#include <optional>
#include <string>
#include <variant>

#include "Document.hh"

namespace {

std::optional<event::NodeName> element_name_of(const Node& payload) {
    if (!std::holds_alternative<SVGNode>(payload)) return std::nullopt;
    const SVGNode& element = std::get<SVGNode>(payload);
    return event::NodeName{element_name(element), element.identity_attr.id};
}

// Character data has no element name or id of its own. The text element around it is the
// thing the user sees and the thing an event should name.
template<typename Source>
event::NodeName named_or_parent(const Source& source, Id node,
                                const Node& payload) {
    const std::optional<event::NodeName> named = element_name_of(payload);
    if (named) return *named;
    const std::optional<Id> parent = source.parent(node);
    return parent ? name_of(source, *parent) : event::NodeName{"text", {}};
}

}  // namespace

event::NodeName name_of(const Document& document, Id node) {
    const std::optional<Node> payload = document.node(node);
    if (!payload) return event::NodeName{"unknown", {}};
    return named_or_parent(document, node, *payload);
}

event::NodeName name_of(const Transaction& transaction, Id node) {
    const std::optional<Node> payload = transaction.node(node);
    if (!payload) return event::NodeName{"unknown", {}};
    return named_or_parent(transaction, node, *payload);
}
