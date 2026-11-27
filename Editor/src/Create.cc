// Building an element. Eight kinds share one body, because what differs between them is
// only the detached subtree they bring: one element, text character data, or a composite
// tree whose nodes are written together.
//
// The second level of the dispatch lives here too: `handle<Create>` is the question of which
// element a create holds, asked where the builders it may answer with are.
#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>

#include "Naming.hh"
#include "NodeRef.hh"
#include "Outcome.hh"
#include "Translations.hh"

namespace {

// One element with an id and a body: every kind builds its own body and comes here for
// the two fields they all share.
Node element(std::string svg_id, std::variant<Shape, Container, Text> body) {
    SVGNode node;
    node.identity_attr = IdentityAttr{std::move(svg_id), ""};
    node.data = std::move(body);
    return Node{std::move(node)};
}

// The character data inside a text element. It is a node of its own, which is why a text
// element is written in two steps and why its words stay where SVG keeps them - inside
// the element, rather than in a string field of it.
Node characters(std::string content) { return Node{PlainText{std::move(content)}}; }

void fill(Node& payload, const std::optional<Color>& color) {
    if (!color) return;
    std::get<SVGNode>(payload).paint_attr.fill = Paint{*color};
}

// A line has no inside to fill, so the one colour it takes is its stroke.
void stroke(Node& payload, const std::optional<Color>& color) {
    if (!color) return;
    std::get<SVGNode>(payload).paint_attr.stroke = Paint{*color};
}

std::optional<Refusal> finite_length(std::string_view attribute, LengthPercentage value) {
    if (!is_finite(value)) return fault::NonFiniteValue{std::string{attribute}};
    return std::nullopt;
}

std::optional<Refusal> nonnegative(std::string_view attribute, LengthPercentage value) {
    if (std::optional<Refusal> problem = finite_length(attribute, value)) return problem;
    if (numeric_value(value) < 0.0F) return fault::NegativeDimension{std::string{attribute}};
    return std::nullopt;
}

std::optional<Refusal> first_problem(
    std::initializer_list<std::optional<Refusal>> problems) {
    for (const std::optional<Refusal>& problem : problems) {
        if (problem) return problem;
    }
    return std::nullopt;
}

std::optional<Refusal> dimension_problem(const CreateRect& intent) {
    return first_problem({finite_length("x", intent.x),
                          finite_length("y", intent.y),
                          nonnegative("width", intent.width),
                          nonnegative("height", intent.height)});
}

std::optional<Refusal> dimension_problem(const CreateCircle& intent) {
    return first_problem({finite_length("cx", intent.cx),
                          finite_length("cy", intent.cy),
                          nonnegative("r", intent.r)});
}

std::optional<Refusal> dimension_problem(const CreateEllipse& intent) {
    return first_problem({finite_length("cx", intent.cx),
                          finite_length("cy", intent.cy),
                          nonnegative("rx", intent.rx),
                          nonnegative("ry", intent.ry)});
}

std::optional<Refusal> dimension_problem(const CreateLine& intent) {
    return first_problem({finite_length("x1", intent.x1),
                          finite_length("y1", intent.y1),
                          finite_length("x2", intent.x2),
                          finite_length("y2", intent.y2)});
}

std::optional<Refusal> point_problem(const std::vector<Shape::Point>& points) {
    for (const Shape::Point& point : points) {
        if (std::optional<Refusal> problem =
                first_problem({finite_length("x", point.x),
                               finite_length("y", point.y)})) {
            return problem;
        }
    }
    return std::nullopt;
}

std::optional<Refusal> dimension_problem(const CreatePolygon& intent) {
    // A generic frontend create makes the empty payload first and fills its
    // points through the same transaction. The Basic command parser still requires
    // three points before it emits that plan.
    if (intent.points.empty()) return std::nullopt;
    if (intent.points.size() < 3) return fault::InvalidPoints{};
    return point_problem(intent.points);
}

std::optional<Refusal> dimension_problem(const CreateText& intent) {
    return first_problem(
        {finite_length("x", intent.x), finite_length("y", intent.y)});
}

std::optional<Refusal> dimension_problem(const CreateGroup&) { return std::nullopt; }

std::optional<Refusal> dimension_problem(const CreateContainer&) { return std::nullopt; }
std::optional<Refusal> dimension_problem(const CreateTextContainer&) { return std::nullopt; }

std::optional<Refusal> id_shape_problem(std::string_view id) {
    if (!valid_svg_id(id)) return fault::InvalidId{std::string{id}};
    if (reserved_svg_id(id)) return fault::ReservedId{std::string{id}};
    return std::nullopt;
}

std::optional<Refusal> duplicate_id_problem(
    const Transaction& transaction, const std::string& id,
    std::unordered_set<std::string>& seen) {
    if (transaction.find(id) || !seen.insert(id).second) {
        return fault::DuplicateId{id};
    }
    return std::nullopt;
}

std::optional<Refusal> element_id_problem(
    const Transaction& transaction, const SVGNode& element,
    std::unordered_set<std::string>& seen) {
    const std::string& id = element.identity_attr.id;
    if (std::optional<Refusal> problem = id_shape_problem(id)) return problem;
    return duplicate_id_problem(transaction, id, seen);
}

std::optional<Refusal> payload_id_problem(
    const Transaction& transaction, const Node& payload,
    std::unordered_set<std::string>& seen) {
    if (!std::holds_alternative<SVGNode>(payload)) return std::nullopt;
    return element_id_problem(transaction, std::get<SVGNode>(payload), seen);
}

std::optional<Refusal> subtree_id_problem(
    const Transaction& transaction, const Subtree& subtree,
    std::unordered_set<std::string>& seen) {
    if (std::optional<Refusal> problem =
            payload_id_problem(transaction, subtree.payload, seen)) {
        return problem;
    }
    for (const Subtree& child : subtree.children) {
        if (std::optional<Refusal> problem =
                subtree_id_problem(transaction, child, seen)) {
            return problem;
        }
    }
    return std::nullopt;
}

}  // namespace

// The one element that is built for an edit rather than for a command: `group` takes
// nodes that already exist and needs somewhere to put them.
Node make_group(std::string svg_id) {
    return element(std::move(svg_id), Container{ChildAttr{}, Container::Group{}});
}

Subtree Editor::new_element(const CreateGroup& intent) const {
    return Subtree{make_group(intent.id), {}};
}

Subtree Editor::new_element(const CreateContainer& intent) const {
    return Subtree{element(intent.id, Container{ChildAttr{}, intent.kind}), {}};
}

Subtree Editor::new_element(const CreateTextContainer& intent) const {
    Text text;
    text.child_attr = ChildAttr{};
    text.specific = intent.kind;
    return Subtree{element(intent.id, std::move(text)), {}};
}

Subtree Editor::new_element(const CreateRect& intent) const {
    Node payload = element(intent.id, Shape{Shape::Rect{intent.x, intent.y, intent.width, intent.height}});
    fill(payload, intent.fill);
    return Subtree{std::move(payload), {}};
}

Subtree Editor::new_element(const CreateCircle& intent) const {
    Node payload = element(intent.id, Shape{Shape::Circle{intent.cx, intent.cy, intent.r}});
    fill(payload, intent.fill);
    return Subtree{std::move(payload), {}};
}

Subtree Editor::new_element(const CreateEllipse& intent) const {
    Node payload = element(intent.id, Shape{Shape::Ellipse{intent.cx, intent.cy, intent.rx, intent.ry}});
    fill(payload, intent.fill);
    return Subtree{std::move(payload), {}};
}

Subtree Editor::new_element(const CreateLine& intent) const {
    Node payload = element(intent.id, Shape{Shape::Line{intent.x1, intent.y1, intent.x2, intent.y2}});
    stroke(payload, intent.stroke);
    return Subtree{std::move(payload), {}};
}

Subtree Editor::new_element(const CreatePolygon& intent) const {
    Node payload = element(intent.id, Shape{Shape::Polygon{intent.points}});
    fill(payload, intent.fill);
    return Subtree{std::move(payload), {}};
}

Subtree Editor::new_element(const CreateText& intent) const {
    Text text;
    text.common.x = maybe_length_percentage(intent.x);
    text.common.y = maybe_length_percentage(intent.y);
    text.child_attr = ChildAttr{};  // an empty child list, filled when children arrive
    return Subtree{element(intent.id, std::move(text)),
                   {Subtree{characters(intent.content), {}}}};
}

template<typename T>
Outcome Editor::create(const T& intent) {
    std::optional<Refusal> problem = dimension_problem(intent);
    if (problem) return refused(Kind::Change, std::move(*problem));

    Subtree built = new_element(intent);
    std::unordered_set<std::string> ids;
    if (std::optional<Refusal> id_problem = subtree_id_problem(transaction(), built, ids)) {
        return refused(Kind::Change, std::move(*id_problem));
    }
    const std::expected<Id, Refusal> parent = resolve_container(intent.parent);
    if (!parent) return refused(Kind::Change, parent.error());

    // The outer translator owns the transaction. A plugin batch can continue staging
    // against this create, and one commit still makes the whole batch undoable together.
    Transaction& edit = transaction();
    const Id node = edit.append_subtree(*parent, std::move(built));
    const bool parent_named = intent.parent_named || !std::holds_alternative<RootRef>(intent.parent);
    return happened(Kind::Change,
                    event::Created{name_of(edit, node), name_of(edit, *parent), parent_named});
}

// The second level of the dispatch: a create is one instruction, and which element it builds
// is the next question. Each kind comes back to handle(), where the builder it has is what
// answers it. create() is defined in this file, so the visit below is also what instantiates
// it for every kind - the kinds are the alternatives of Create, and nothing is listed twice.
template<> Outcome Editor::handle<Create>(const Create& intent) {
    return std::visit([this](const auto& element) { return handle(element); }, intent);
}

template<> Outcome Editor::handle<CreateRect>(const CreateRect& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateCircle>(const CreateCircle& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateEllipse>(const CreateEllipse& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateLine>(const CreateLine& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreatePolygon>(const CreatePolygon& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateText>(const CreateText& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateGroup>(const CreateGroup& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateContainer>(
    const CreateContainer& intent) {
    return create(intent);
}

template<> Outcome Editor::handle<CreateTextContainer>(
    const CreateTextContainer& intent) {
    return create(intent);
}
