#include "TreeStoreSupport.hh"

#include <stdexcept>
#include <utility>
#include <variant>

namespace {

template<typename Action>
struct VisitData {
    Action& action;

    void operator()(SVGNode& value) const { std::visit(action, value.data); }
    void operator()(PlainText&) const {}
};

}  // namespace

std::optional<ChildAttr> child_attr_of(const Node& node) {
    struct Reader {
        std::optional<ChildAttr> result;
        void operator()(const Shape&) {}
        void operator()(const Container& value) { result = value.child_attr; }
        void operator()(const Text& value) { result = value.child_attr; }
    } reader;
    if (!std::holds_alternative<SVGNode>(node)) return std::nullopt;
    std::visit(reader, std::get<SVGNode>(node).data);
    return reader.result;
}

bool set_child_attr(Node& node, const ChildAttr& attr) {
    if (!std::holds_alternative<SVGNode>(node)) return false;
    struct Writer {
        const ChildAttr& attr;
        bool placed = false;
        void operator()(Shape&) const {}
        void operator()(Container& value) {
            value.child_attr = attr;
            placed = true;
        }
        void operator()(Text& value) {
            value.child_attr = attr;
            placed = true;
        }
    } writer{attr};
    std::visit(writer, std::get<SVGNode>(node).data);
    return writer.placed;
}

namespace tree_store_detail {

Links links_of(const Node& node) {
    return std::visit(
        [](const auto& value) {
            return Links{value.parent_id, value.previous_sibling,
                         value.next_sibling};
        },
        node);
}

std::optional<std::string_view> svg_id_of(const Node& node) {
    const SVGNode* element = std::get_if<SVGNode>(&node);
    if (element == nullptr) return std::nullopt;
    const std::string& id = element->identity_attr.id;
    if (id.empty()) return std::nullopt;
    return std::string_view{id};
}

void set_links(Node& node, Links links) {
    std::visit(
        [links](auto& value) {
            value.parent_id = links.parent;
            value.previous_sibling = links.previous;
            value.next_sibling = links.next;
        },
        node);
}

std::optional<NodeRef> staged_node(Edit& edit, Id id) {
    const auto found = edit.find(id);
    if (!found) return std::nullopt;
    return *found;
}

NodeRef require_staged(Edit& edit, Id id) {
    const std::optional<NodeRef> found = staged_node(edit, id);
    if (!found) throw std::out_of_range("TreeStore: no live node at this id");
    return *found;
}

Links links_in(Edit& edit, Id id) {
    return links_of(require_staged(edit, id).get());
}

std::optional<ChildAttr> child_attr_in(Edit& edit, Id id) {
    return child_attr_of(require_staged(edit, id).get());
}

}  // namespace tree_store_detail
