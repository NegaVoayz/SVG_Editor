#pragma once

#include <cstdio>
#include <exception>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "Document.hh"

namespace document_test {

inline int failures = 0;

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

inline std::vector<Id> child_ids(const Document& document, Id parent) {
    std::vector<Id> result;
    for (const Id child : document.children(parent)) result.push_back(child);
    return result;
}

inline Node group(std::string svg_id) {
    SVGNode element;
    element.identity_attr.id = std::move(svg_id);
    element.data = Container{ChildAttr{}, Container::Group{}};
    return Node{std::move(element)};
}

inline Node rect(std::string svg_id) {
    SVGNode element;
    element.identity_attr.id = std::move(svg_id);
    const Length zero{0.0F, Length::Unit::UserUnit};
    const Length ten{10.0F, Length::Unit::UserUnit};
    element.data = Shape{Shape::Rect{zero, zero, ten, ten}};
    return Node{std::move(element)};
}

inline Node svg_root() {
    SVGNode element;
    element.data = Container{ChildAttr{}, Container::SVG{}};
    return Node{std::move(element)};
}

template<typename Action>
bool throws(Action&& action) {
    try {
        action();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

inline const SVGNode* element_of(const Node& payload) {
    return std::get_if<SVGNode>(&payload);
}

inline std::optional<Container::SVG> canvas_of_element(const SVGNode& element) {
    const Container* container = std::get_if<Container>(&element.data);
    if (container == nullptr) return std::nullopt;
    const Container::SVG* canvas =
        std::get_if<Container::SVG>(&container->specific);
    if (canvas == nullptr) return std::nullopt;
    return *canvas;
}

inline std::optional<Container::SVG> canvas_of_payload(const Node& payload) {
    const SVGNode* element = element_of(payload);
    return element == nullptr ? std::nullopt : canvas_of_element(*element);
}

inline std::optional<Container::SVG> canvas_of(const Document& document) {
    if (!document.has_document()) return std::nullopt;
    const std::optional<Node> payload = document.node(document.root());
    return payload ? canvas_of_payload(*payload) : std::nullopt;
}

inline std::optional<TouchedKind> kind_of(const TouchedNodes& touched, Id id) {
    for (const TouchedNode& change : touched) {
        if (change.node == id) return change.kind;
    }
    return std::nullopt;
}

struct ClaimsChildren {};

struct HasLink {
    ChildAttr child_attr;
};

struct NarrowLink {
    struct {
        int first_child;
        int last_child;
    } child_attr;
};

struct Unheld {};

static_assert(!std::is_copy_constructible_v<Document>);
static_assert(!std::is_move_constructible_v<Document>);
static_assert(ChildHolder<Container>);
static_assert(ChildHolder<Text>);
static_assert(!ChildHolder<Shape>);
static_assert(!ChildHolder<PlainText>);
static_assert(!ChildHolder<SVGNode>);
static_assert(Element<SVGNode>);
static_assert(!Element<PlainText>);
static_assert(ChildHolder<HasLink>);
static_assert(!ChildHolder<ClaimsChildren>);
static_assert(!ChildHolder<NarrowLink>);
static_assert(Linked<SVGNode>);
static_assert(Linked<PlainText>);
static_assert(!Linked<Unheld>);

void check_number_formatting();
void check_initial_document();
void check_name_overlay();
void check_commit_and_versions();
void check_undo_redo();
void check_transaction_cleanup();
void check_tree_moves();
void check_staged_replacement();
void check_reset_and_clear();
void check_branching();
void check_checkout();
void check_shared_commits();

}  // namespace document_test

#define CHECK(condition) document_test::check((condition), #condition, __LINE__)
