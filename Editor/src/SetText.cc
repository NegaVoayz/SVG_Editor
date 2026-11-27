#include "SetShared.hh"

#include <utility>
#include <vector>

namespace svg_editor::editor_set {

namespace {

std::vector<Id> text_children_of(const Transaction& document, Id node) {
    std::vector<Id> children;
    for (const Id child : document.children(node)) {
        const std::optional<Node> payload = document.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            children.push_back(child);
        }
    }
    return children;
}

Outcome replace_plain_text(Transaction& document, Id node,
                           const PlainText& current, const std::string& value) {
    PlainText text = current;
    text.content = value;
    document.update(node, Node{std::move(text)});
    return happened(Kind::Change,
                    event::ContentSet{name_of(document, node), value});
}

Outcome replace_text_children(Transaction& document, Id node,
                              const std::string& value) {
    const std::vector<Id> children = text_children_of(document, node);
    if (children.empty()) {
        PlainText text;
        text.content = value;
        document.append_child(node, Node{std::move(text)});
        return happened(Kind::Change,
                        event::ContentSet{name_of(document, node), value});
    }

    std::optional<Node> first = document.node(children.front());
    std::get<PlainText>(*first).content = value;
    document.update(children.front(), std::move(*first));
    for (std::size_t index = 1; index < children.size(); ++index) {
        document.erase(children[index]);
    }
    return happened(Kind::Change,
                    event::ContentSet{name_of(document, node), value});
}

Outcome text_parent_result(Transaction& document, Id node,
                           const std::string& value,
                           std::string_view attribute) {
    const std::optional<Node> payload = document.node(node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{attribute}});
    }
    const SVGNode& element = std::get<SVGNode>(*payload);
    if (!std::holds_alternative<Text>(element.data)) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{attribute}});
    }
    return replace_text_children(document, node, value);
}

}  // namespace

Outcome set_text(Transaction& document, Id node, const std::string& value,
                 std::string_view attribute) {
    const std::optional<Node> payload = document.node(node);
    if (!payload) return refused(Kind::Change, fault::InternalError{});
    if (std::holds_alternative<PlainText>(*payload)) {
        return replace_plain_text(document, node,
                                  std::get<PlainText>(*payload), value);
    }
    return text_parent_result(document, node, value, attribute);
}

Outcome apply(Transaction& document, Id node, const SetDx& intent) {
    if (std::optional<Refusal> problem = finite_value(SetDx::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        if (!std::holds_alternative<Text>(element.data)) return false;
        std::get<Text>(element.data).common.dx =
            maybe_length_percentage(intent.value);
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetDy& intent) {
    if (std::optional<Refusal> problem = finite_value(SetDy::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        if (!std::holds_alternative<Text>(element.data)) return false;
        std::get<Text>(element.data).common.dy =
            maybe_length_percentage(intent.value);
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetTextAnchor& intent) {
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        if (!std::holds_alternative<Text>(element.data)) return false;
        std::get<Text>(element.data).common.text_anchor = intent.value;
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetFontSize& intent) {
    if (std::optional<Refusal> problem =
            nonnegative(SetFontSize::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        if (!std::holds_alternative<Text>(element.data)) return false;
        std::get<Text>(element.data).common.font_size =
            maybe_length_percentage(intent.value);
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetHref& intent) {
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        if (!std::holds_alternative<Text>(element.data)) return false;
        Text& text = std::get<Text>(element.data);
        if (!std::holds_alternative<Text::Path>(text.specific)) return false;
        std::get<Text::Path>(text.specific).href = intent.value;
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetText& intent) {
    return set_text(document, node, intent.value, SetText::name);
}

Outcome apply(Transaction& document, Id node, const SetContent& intent) {
    return set_text(document, node, intent.value, SetContent::name);
}

}  // namespace svg_editor::editor_set
