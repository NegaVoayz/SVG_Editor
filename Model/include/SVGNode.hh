#pragma once
#include <array>
#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "BasicType.hh"
#include "Attr.hh"

struct Shape {
    struct Rect { LengthPercentage x, y, w, h; };
    struct Circle { LengthPercentage cx, cy, r; };
    struct Ellipse { LengthPercentage cx, cy, rx, ry; };
    struct Line { LengthPercentage x1, y1, x2, y2; };
    struct Point { LengthPercentage x, y; };
    struct Polygon { std::vector<Point> points; };
    using Kinds = std::variant<Rect,Circle,Ellipse,Line,Polygon>;
    Kinds specific;
};

struct PlainText {
    std::string content;

    // Character data is a node of the tree like any other - a text element holds it - so
    // it carries its own place in the tree. The link is the node id, not a row in another
    // hive: one Node is the whole record the MVCC hive stores.
    Id parent_id = no_id;
    Id previous_sibling = no_id;
    Id next_sibling = no_id;
};

struct Text { 
    enum class Anchor { Start, Middle, End };

    struct Common {
        MaybeLengthPercentage x, y, dx, dy;
        std::optional<Anchor> text_anchor;
        MaybeLengthPercentage font_size;
    } common;

    ChildAttr child_attr;
    struct Wrapper {};
    struct Span {};
    struct Path { MaybeLengthPercentage startOffset; std::string href; };
    using Kinds = std::variant<Wrapper,Span,Path>;
    Kinds specific;
};

struct Container {
    ChildAttr child_attr;

    // A composite kind is still an ordinary SVG group. The marker says which derived
    // children belong to it, while a reader without the plugin can treat it as a <g>.
    struct Group {
        std::string data_kind;  // empty for an ordinary group
    };
    struct Defs {};
    // The four numbers of a viewBox, in the order SVG writes them. They are plain
    // numbers: a viewBox has no units of its own, because it maps user units onto the
    // viewport rather than measuring in them.
    struct ViewBox {
        float min_x, min_y, width, height;
    };
    // The root element's own size, which is the canvas of the document: it belongs
    // to the <svg> element and not to the document beside it, because that is where
    // SVG writes it and what the serializer will write it back out of.
    struct SVG {
        // A new canvas belongs to the SVG namespace. A file may declare another one,
        // and an empty value means the file declared none; the writer supplies the
        // standard declaration rather than producing a root that is not SVG.
        static constexpr std::string_view default_xmlns = "http://www.w3.org/2000/svg";
        MaybeLengthPercentage width, height;
        std::string xmlns = std::string{default_xmlns};
        std::optional<ViewBox> view_box = std::nullopt;
    };
    struct Symbol {};
    struct Switch {};
    using Kinds = std::variant<Group, Defs, SVG, Symbol, Switch>;
    Kinds specific;
};

struct SVGNode {
    IdentityAttr identity_attr;
    PaintAttr paint_attr;
    TransformAttr transform_attr;

    // Where this node sits. The ids are node ids in the same hive, and no_id is the root's
    // parent and the end of either sibling list. A move rewrites this small part of the
    // node record; the MVCC hive keeps the old version for snapshots.
    Id parent_id = no_id;
    Id previous_sibling = no_id;
    Id next_sibling = no_id;

    std::variant<Shape,Container,Text> data;
};

using Node = std::variant<SVGNode, PlainText>;

// A tree that is not in the document yet: a payload and the trees below it. A place in
// the document is what insertion gives, so a detached subtree carries no links.
struct Subtree {
    Node payload;
    std::vector<Subtree> children;
};

inline std::string_view text_anchor_text(Text::Anchor anchor) {
    static constexpr std::array<std::string_view, 3> names{
        "start", "middle", "end"};
    const auto index = static_cast<std::size_t>(anchor);
    return index < names.size() ? names[index] : names.front();
}

inline std::string to_text(const Container::ViewBox& box) {
    return number_text(box.min_x) + " " + number_text(box.min_y) + " " + number_text(box.width) + " " +
           number_text(box.height);
}

inline std::string svg_text(const Container::ViewBox& box) {
    return exact_number_text(box.min_x) + " " + exact_number_text(box.min_y) + " " +
           exact_number_text(box.width) + " " + exact_number_text(box.height);
}

inline std::string point_text(const Shape::Point& point, bool exact) {
    std::string text =
        exact ? svg_text(point.x) : to_text(point.x);
    text += ',';
    text += exact ? svg_text(point.y) : to_text(point.y);
    return text;
}

inline std::string points_text(const std::vector<Shape::Point>& points, bool exact) {
    std::string text;
    for (const Shape::Point& point : points) {
        if (!text.empty()) text += ' ';
        text += point_text(point, exact);
    }
    return text;
}

// The SVG element that can be a parent of shapes and other containers. A text also has
// child storage, for its character data, but it is not a container a user can put an
// element inside.
inline bool is_container(const Node& node) {
    if (!std::holds_alternative<SVGNode>(node)) return false;
    return std::holds_alternative<Container>(std::get<SVGNode>(node).data);
}

// Whether a payload type carries its place in the tree.
template<typename T>
concept Linked = requires(T candidate, Id link) {
    { candidate.parent_id = link } -> std::same_as<Id&>;
    { candidate.previous_sibling = link } -> std::same_as<Id&>;
    { candidate.next_sibling = link } -> std::same_as<Id&>;
};

// A node is the whole record the hive stores: there is no wrapper around the variant, so
// every alternative of it has to carry its own place. Folding over the alternatives is how
// that is checked without listing them, and a new kind of node that forgets a link is a
// build error here.
template<typename... Alternatives>
consteval bool all_linked(std::variant<Alternatives...>*) {
    return (Linked<Alternatives> && ...);
}
static_assert(all_linked(static_cast<Node*>(nullptr)), "every alternative of Node needs its tree links");

// Whether a payload type can hold children: it is the types that have the first/last child
// storage, and nothing lists them. The answer is not a claim that can be wrong: a type
// saying it does without the members does not satisfy this, and neither does one whose
// members are not Ids.
template<typename T>
concept ChildHolder = requires(T candidate, Id id) {
    { candidate.child_attr.first_child = id } -> std::same_as<Id&>;
    { candidate.child_attr.last_child = id } -> std::same_as<Id&>;
};

// A node that is an SVG element carries the variant of what element it is; character data is
// the other alternative of Node and carries nothing. Asking for `.data` tells the two apart
// without naming either.
template<typename T>
concept Element = requires(T candidate) { candidate.data; };
