#include "Planner.hh"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "Exhaustive.hh"
#include "Event.hh"
#include "Intent.hh"
#include "NodeRef.hh"
#include "Outcome.hh"
#include "Refusal.hh"
#include "View.hh"

namespace {

template<typename... Functions>
struct Overload : Functions... {
    using Functions::operator()...;
};

template<typename... Functions>
Overload(Functions...) -> Overload<Functions...>;

template<typename T>
ElementData element_data_of(const T&) {
    static_assert(always_false<T>, "no view projection for this element payload");
    return Shape{};
}

template<>
ElementData element_data_of<Shape>(const Shape& payload) {
    return payload;
}

template<>
ElementData element_data_of<Container>(const Container& payload) {
    return ContainerShape{payload.specific};
}

template<>
ElementData element_data_of<Text>(const Text& payload) {
    return TextShape{payload.common, payload.specific};
}

// Project one stored payload onto the storage-independent view vocabulary. The SVGNode
// links stay in Model; only the element's named attributes and data cross the boundary.
struct ShapeOf {
    NodeShape operator()(const SVGNode& element) const {
        ElementData data = std::visit(
            [](const auto& payload) -> ElementData {
                using T = std::remove_cvref_t<decltype(payload)>;
                return element_data_of<T>(payload);
            },
            element.data);
        return ElementShape{element.identity_attr, element.paint_attr, std::move(data)};
    }
    NodeShape operator()(const PlainText& text) const { return CharacterView{text.content}; }
    template <class T>
    NodeShape operator()(const T&) const {
        static_assert(always_false<T>, "no view shape for this node payload");
        return CharacterView{};
    }
};

NodeShape shape_of(const Node& payload) { return std::visit(ShapeOf{}, payload); }

// The words of a text element: what the character data under it says. SVG keeps text
// in children rather than in an attribute, and a tree in which every word is a line
// of its own is unreadable, so the two are handed to the front end together.
std::string content_of(const Editor& editor, Id node) {
    std::string text;
    for (const Id child : editor.view_children(node)) {
        const std::optional<Node> payload = editor.view_node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            text += std::get<PlainText>(*payload).content;
        }
    }
    return text;
}

// A shown node's parent, when it is not the root. The payload travels with the parent id
// because a view is a snapshot: the front end names the parent from this copy rather than
// reaching back into the document after the read has returned.
std::optional<NodeParent> parent_of(const Editor& editor, Id node) {
    const std::optional<Id> parent = editor.view_parent(node);
    if (!parent) return std::nullopt;

    const std::optional<Node> payload = editor.view_node(*parent);
    if (!payload) return std::nullopt;
    return NodeParent{*parent, std::get<ElementShape>(shape_of(*payload))};
}

struct NodeLookup {
    const Editor& editor;

    std::optional<Id> operator()(const RootRef&) const {
        const Id root = editor.root();
        return root == no_id ? std::nullopt : std::optional<Id>{root};
    }

    std::optional<Id> operator()(const HandleRef& reference) const {
        const Id id = reference.id;
        return editor.view_node(id) ? std::optional<Id>{id} : std::nullopt;
    }

    std::optional<Id> operator()(const SvgIdRef& reference) const {
        if (reference.name == "svg") {
            const Id root = editor.root();
            if (root != no_id) return root;
        }
        return editor.view_find(reference.name);
    }
};

std::optional<Id> look_up(const Editor& editor, const NodeRef& reference) {
    return std::visit(NodeLookup{editor}, reference);
}

struct DocumentNodeLookup {
    const Document& document;

    std::optional<Id> operator()(const RootRef&) const {
        const Id root = document.root();
        return root == no_id ? std::nullopt : std::optional<Id>{root};
    }

    std::optional<Id> operator()(const HandleRef& reference) const {
        return document.has_node(reference.id)
                   ? std::optional<Id>{reference.id}
                   : std::nullopt;
    }

    std::optional<Id> operator()(const SvgIdRef& reference) const {
        if (reference.name == "svg") {
            const Id root = document.root();
            if (root != no_id) return root;
        }
        return document.find(reference.name);
    }
};

std::optional<Id> look_up(const Document& document, const NodeRef& reference) {
    return std::visit(DocumentNodeLookup{document}, reference);
}

}  // namespace

Planner::Planner(Document& document, Editor& editor, FileSystem& filesystem)
    : document_(document), editor_(editor), filesystem_(filesystem) {}

// The routes that are not the Editor's: the primary template in the header sends every
// change instruction there, so what is left is what the Planner itself answers - the
// views, and which document is being edited. Each of these is short enough to read
// where it is routed, so there is no second place to look for what one of them does.
template<> Outcome Planner::handle<ShowChildren>(const ShowChildren& intent) {
    if (!editor_.has_document()) return no_document(Kind::View);
    const std::optional<Id> node = look_up(editor_, intent.node);
    if (!node) return refused(Kind::View, fault::MissingShape{intent.node});

    ChildrenView view{*node, {}};
    for (const Id child : editor_.view_children(*node)) {
        const std::optional<Node> payload = editor_.view_node(child);
        if (!payload) return refused(Kind::View, fault::InternalError{});
        view.children.push_back(ChildView{
            child, shape_of(*payload), content_of(editor_, child),
            editor_.view_transform(child)});
    }
    return viewed(Kind::View, View{std::move(view)});
}

template<> Outcome Planner::handle<Show>(const Show& intent) {
    if (!editor_.has_document()) return no_document(Kind::View);
    const std::optional<Id> node = look_up(editor_, intent.node);
    if (!node) return refused(Kind::View, fault::MissingShape{intent.node});

    const std::optional<Node> payload = editor_.view_node(*node);
    if (!payload) return refused(Kind::View, fault::InternalError{});  // cannot happen: look_up
    return viewed(Kind::View, View{NodeView{*node, shape_of(*payload), content_of(editor_, *node),
                                            parent_of(editor_, *node), editor_.view_transform(*node)}});
}

template<> Outcome Planner::handle<HasChanged>(const HasChanged& intent) {
    if (!document_.has_document()) return no_document(Kind::View);
    // Read the current checkout rather than the Editor's staged view. The underlying
    // predicate is defined by a hive snapshot and does not include an open overlay.
    const std::optional<Id> node = look_up(document_, intent.node);
    if (!node) return refused(Kind::View, fault::MissingShape{intent.node});
    return viewed(Kind::View,
                  View{ChangeView{intent.node, document_.has_previous_version(*node)}});
}

template<> Outcome Planner::handle<ShowHistory>(const ShowHistory& intent) {
    if (!editor_.has_document()) return no_document(Kind::View);
    return viewed(Kind::View, View{editor_.history(intent.limit)});
}

Outcome Planner::dispatch(const Intent& intent) {
    return std::visit(
        Overload{
            [this](const Create& value) { return change(value); },
            [this](const Delete& value) { return change(value); },
            [this](const Move& value) { return change(value); },
            [this](const ScaleBy& value) { return change(value); },
            [this](const Group& value) { return change(value); },
            [this](const Ungroup& value) { return change(value); },
            [this](const AddTo& value) { return change(value); },
            [this](const Front& value) { return change(value); },
            [this](const Back& value) { return change(value); },
            [this](const Set& value) { return change(value); },
            [this](const SetModelKind& value) { return change(value); },
            [this](const SetCanvas& value) { return change(value); },
            [this](const Undo& value) { return change(value); },
            [this](const Redo& value) { return change(value); },
            [this](const Checkout& value) { return change(value); },
            [this](const Init& value) { return context(value); },
            [this](const Read& value) { return context(value); },
            [this](const Save& value) { return context(value); },
            [this](const ListDirectory& value) { return context(value); },
            [this](const ShowChildren& value) { return handle(value); },
            [this](const Show& value) { return handle(value); },
            [this](const HasChanged& value) { return handle(value); },
            [this](const ShowHistory& value) { return handle(value); },
        },
        intent);
}

Outcome Planner::dispatch_staged(const Intent& intent) {
    return std::visit(
        Overload{
            [this](const Create& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Delete& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Move& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const ScaleBy& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Group& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Ungroup& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const AddTo& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Front& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Back& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Set& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const SetModelKind& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const SetCanvas& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Undo& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Redo& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const Checkout& value) { return editor_.stage(ChangeIntent{value}); },
            [this](const ShowChildren& value) { return handle(value); },
            [this](const Show& value) { return handle(value); },
            [this](const HasChanged& value) { return handle(value); },
            [this](const ShowHistory& value) { return handle(value); },
            [](const Init&) {
                return refused(Kind::Context, fault::PluginError{
                    "", "file operations cannot run inside a tree transaction"});
            },
            [](const Read&) {
                return refused(Kind::Context, fault::PluginError{
                    "", "file operations cannot run inside a tree transaction"});
            },
            [](const Save&) {
                return refused(Kind::Context, fault::PluginError{
                    "", "file operations cannot run inside a tree transaction"});
            },
            [](const ListDirectory&) {
                return refused(Kind::Context, fault::PluginError{
                    "", "file operations cannot run inside a tree transaction"});
            },
        },
        intent);
}
