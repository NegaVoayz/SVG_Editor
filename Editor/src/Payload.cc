// The edits that change what a node holds and nothing about where it sits: a move and a
// scale, which may change a node's transform, a leaf's own values, or a container's
// descendants, and the canvas, which is the same arithmetic on the root element's values.
//
// Every edit is one transaction, which is what makes it one undo step: the nodes keep
// their places in the tree, so their handles still name them after.
#include <cmath>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Geometry.hh"
#include "Naming.hh"
#include "NodeRef.hh"
#include "Outcome.hh"
#include "Translations.hh"
#include "Units.hh"

namespace {

bool has_children(const Transaction& transaction, Id node) {
    for (const Id child : transaction.children(node)) {
        static_cast<void>(child);
        return true;
    }
    return false;
}

// Whether a node already has a coordinate system of its own. A parent-space value written
// into the params under such a node would be read in that node's local units, which is
// exactly how a 90-degree rotation turns an x offset into a y offset.
bool carries_transform(const Node& payload) {
    return std::holds_alternative<SVGNode>(payload) &&
           !is_identity(std::get<SVGNode>(payload).transform_attr.transform);
}

// Omitted selectors mean params and cascade. A container's cascade walks its descendants;
// a non-container has no container descendants, so its cascade changes the node itself.
//
// Params are read in the coordinate system the node's own transform establishes, while a
// move or scale offset is in the parent's. Once the node carries a transform, those are
// different systems, so the operation pre-multiplies the matrix: `T(10 0) * R(90)` moves
// right, where writing x += 10 under the rotation moves down. A matrix edit is exact for
// every form SVG allows, including a skew, a non-uniform scale or a unit-bearing
// translation, where converting the offset into local params would have to approximate the
// inverse. This is the same boundary a cascade already applies to a transformed
// descendant; here it is the node the instruction named.
std::expected<EditMode, Refusal> transform_mode(EditScope scope) {
    if (scope != EditScope::Default) {
        return std::unexpected(Refusal{fault::TransformHasNoScope{}});
    }
    return EditMode::Transform;
}

EditMode cascade_mode(bool container, bool transformed) {
    return transformed ? EditMode::Transform
                       : (container ? EditMode::Cascade : EditMode::Params);
}

// A container has no params of its own, so restricting the edit to the node means
// changing the one value it does own: its transform.
EditMode restricted_mode(bool container, bool transformed) {
    if (container) return EditMode::ContainerTransform;
    return transformed ? EditMode::Transform : EditMode::Params;
}

bool cascade_scope(EditScope scope) {
    return scope == EditScope::Default || scope == EditScope::Cascade;
}

std::expected<EditMode, Refusal> resolve_mode(const Node& payload, EditTarget target, EditScope scope) {
    if (target == EditTarget::Transform) return transform_mode(scope);
    const bool container = is_container(payload);
    const bool transformed = carries_transform(payload);
    if (cascade_scope(scope)) {
        return cascade_mode(container, transformed);
    }
    return restricted_mode(container, transformed);
}

// A cascade changes params where it safely can, and stops at every node that already has
// a transform. At that boundary the operation is pre-multiplied into the node's matrix
// instead: the whole subtree then moves or scales in the parent's coordinate system, and
// the values below keep the units and scale they were written with.
struct CascadePlan {
    std::vector<std::pair<Id, Node>> params;
    std::vector<std::pair<Id, Node>> transformed;
};

bool skippable(const std::optional<Node>& payload) {
    return !payload || std::holds_alternative<PlainText>(*payload);
}

std::optional<Refusal> translation_axis(const LengthPercentage& offset,
                                        const LengthPercentage& current) {
    if (!Geometry::sum(offset, current)) {
        return Refusal{fault::IncompatibleLengths{offset, current}};
    }
    return std::nullopt;
}

std::optional<Refusal> replace_transform(Transform& current,
                                         const Transform& operation) {
    const std::optional<Transform> composed = compose(operation, current);
    if (!composed) {
        return Refusal{fault::IncompatibleLengths{operation.e, current.e}};
    }
    current = *composed;
    return std::nullopt;
}

// Pre-multiplying here applies to this node and everything under it, so descending would
// apply the operation a second time in the wrong coordinate system.
std::optional<Refusal> transformed_child(Node& payload,
                                         const Transform& operation) {
    Transform& current = std::get<SVGNode>(payload).transform_attr.transform;
    if (std::optional<Refusal> problem =
            translation_axis(operation.e, current.e)) {
        return problem;
    }
    if (std::optional<Refusal> problem =
            translation_axis(operation.f, current.f)) {
        return problem;
    }
    return replace_transform(current, operation);
}

// The plan is collected before a transaction opens, so one bad param refuses the whole
// cascade without leaving a partial edit behind.
template<typename Apply>
std::optional<Refusal> plan_descendants(const Transaction& transaction, Id parent,
                                        const Transform& operation, Apply apply,
                                        CascadePlan& plan);

template<typename Apply>
std::optional<Refusal> plan_plain_node(const Transaction& transaction, Id child,
                                       Node& payload, const Transform& operation,
                                       Apply apply, CascadePlan& plan) {
    if (!is_container(payload)) {
        if (std::optional<Refusal> problem = apply(payload)) return problem;
        plan.params.emplace_back(child, std::move(payload));
    }
    return plan_descendants(transaction, child, operation, apply, plan);
}

template<typename Apply>
std::optional<Refusal> plan_node(const Transaction& transaction, Id child,
                                 Node& payload, const Transform& operation,
                                 Apply apply, CascadePlan& plan) {
    if (carries_transform(payload)) {
        if (std::optional<Refusal> problem =
                transformed_child(payload, operation)) {
            return problem;
        }
        plan.transformed.emplace_back(child, std::move(payload));
        return std::nullopt;
    }
    return plan_plain_node(transaction, child, payload, operation, apply, plan);
}

template<typename Apply>
std::optional<Refusal> plan_child(const Transaction& transaction, Id child,
                                  std::optional<Node>& payload,
                                  const Transform& operation, Apply apply,
                                  CascadePlan& plan) {
    if (skippable(payload)) return std::nullopt;
    return plan_node(transaction, child, *payload, operation, apply, plan);
}

template<typename Apply>
std::optional<Refusal> plan_descendants(const Transaction& transaction, Id parent,
                                        const Transform& operation, Apply apply,
                                        CascadePlan& plan) {
    for (const Id child : transaction.children(parent)) {
        std::optional<Node> payload = transaction.node(child);
        if (std::optional<Refusal> problem =
                plan_child(transaction, child, payload, operation, apply, plan)) {
            return problem;
        }
    }
    return std::nullopt;
}

void stage_cascade(Transaction& edit, CascadePlan& plan) {
    if (plan.params.empty() && plan.transformed.empty()) return;
    for (auto& [id, payload] : plan.params) edit.update(id, std::move(payload));
    for (auto& [id, payload] : plan.transformed) edit.update(id, std::move(payload));
}

}  // namespace

Outcome Editor::handle(const Move& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());

    std::optional<Node> payload = edit.node(*node);
    if (!payload) return refused(Kind::Change, fault::InternalError{});

    const std::expected<EditMode, Refusal> mode = resolve_mode(*payload, intent.target, intent.scope);
    if (!mode) return refused(Kind::Change, mode.error());

    const bool zero_offset = std::holds_alternative<Length>(intent.dx) &&
                             std::holds_alternative<Length>(intent.dy) &&
                             std::get<Length>(intent.dx).value == 0.0F &&
                             std::get<Length>(intent.dy).value == 0.0F;
    if (zero_offset) return happened(Kind::Change, event::NothingMoved{});

    const event::NodeName named = name_of(edit, *node);
    const fault::EmptyContainer empty{std::string{named.element}, named.svg_id};

    if ((*mode == EditMode::Transform || *mode == EditMode::ContainerTransform) && is_container(*payload) &&
        !has_children(edit, *node)) {
        return refused(Kind::Change, empty);
    }

    if (*mode == EditMode::Transform || *mode == EditMode::ContainerTransform) {
        if (!std::holds_alternative<SVGNode>(*payload)) {
            return refused(Kind::Change, fault::TextCannotMove{});
        }
        if (!is_finite(intent.dx)) return refused(Kind::Change, fault::NonFiniteValue{"offset x"});
        if (!is_finite(intent.dy)) return refused(Kind::Change, fault::NonFiniteValue{"offset y"});

        const Transform& current = std::get<SVGNode>(*payload).transform_attr.transform;
        if (!Geometry::sum(intent.dx, current.e)) {
            return refused(Kind::Change, fault::IncompatibleLengths{intent.dx, current.e});
        }
        if (!Geometry::sum(intent.dy, current.f)) {
            return refused(Kind::Change, fault::IncompatibleLengths{intent.dy, current.f});
        }
        const std::optional<Transform> moved = compose(translated(intent.dx, intent.dy), current);
        if (!moved) return refused(Kind::Change, fault::IncompatibleLengths{intent.dx, current.e});
        std::get<SVGNode>(*payload).transform_attr.transform = *moved;

        edit.update(*node, std::move(*payload));
        return happened(Kind::Change, event::Moved{named, intent.dx, intent.dy, *mode, 1});
    }

    if (*mode == EditMode::Params) {
        std::optional<Refusal> problem = Geometry::translate_params(*payload, intent.dx, intent.dy);
        if (problem) return refused(Kind::Change, std::move(*problem));

        edit.update(*node, std::move(*payload));
        return happened(Kind::Change, event::Moved{named, intent.dx, intent.dy, EditMode::Params, 1});
    }

    const Transform operation = translated(intent.dx, intent.dy);
    CascadePlan plan;
    std::optional<Refusal> problem = plan_descendants(
        edit, *node, operation,
        [&intent](Node& child) { return Geometry::translate_params(child, intent.dx, intent.dy); }, plan);
    if (problem) return refused(Kind::Change, std::move(*problem));
    if (plan.params.empty() && plan.transformed.empty()) {
        return refused(Kind::Change, empty);
    }
    stage_cascade(edit, plan);
    return happened(Kind::Change,
                    event::Moved{named, intent.dx, intent.dy, EditMode::Cascade,
                                 plan.params.size() + plan.transformed.size()});
}

Outcome Editor::handle(const ScaleBy& intent) {
    Transaction& edit = transaction();
    const std::expected<Id, Refusal> node = resolve(intent.node);
    if (!node) return refused(Kind::Change, node.error());

    if (!std::isfinite(intent.factor) || !(intent.factor > 0.0F)) {
        return refused(Kind::Change, fault::ScaleFactorNotPositive{});
    }

    std::optional<Node> payload = edit.node(*node);
    if (!payload) return refused(Kind::Change, fault::InternalError{});

    const std::expected<EditMode, Refusal> mode = resolve_mode(*payload, intent.target, intent.scope);
    if (!mode) return refused(Kind::Change, mode.error());

    const event::NodeName named = name_of(edit, *node);
    const fault::EmptyContainer empty{std::string{named.element}, named.svg_id};

    if ((*mode == EditMode::Transform || *mode == EditMode::ContainerTransform) && is_container(*payload) &&
        !has_children(edit, *node)) {
        return refused(Kind::Change, empty);
    }

    if (*mode == EditMode::Transform || *mode == EditMode::ContainerTransform) {
        if (!std::holds_alternative<SVGNode>(*payload)) {
            return refused(Kind::Change, fault::TextCannotScale{});
        }

        const Transform& current = std::get<SVGNode>(*payload).transform_attr.transform;
        const std::optional<Transform> scaled_transform = compose(scaled(intent.factor, intent.factor), current);
        if (!scaled_transform) return refused(Kind::Change, fault::InternalError{});
        std::get<SVGNode>(*payload).transform_attr.transform = *scaled_transform;

        edit.update(*node, std::move(*payload));
        return happened(Kind::Change, event::Scaled{named, intent.factor, *mode, 1});
    }

    if (*mode == EditMode::Params) {
        std::optional<Refusal> problem = Geometry::scale_params(*payload, intent.factor);
        if (problem) return refused(Kind::Change, std::move(*problem));

        edit.update(*node, std::move(*payload));
        return happened(Kind::Change, event::Scaled{named, intent.factor, EditMode::Params, 1});
    }

    const Transform operation = scaled(intent.factor, intent.factor);
    CascadePlan plan;
    std::optional<Refusal> problem = plan_descendants(
        edit, *node, operation,
        [&intent](Node& child) { return Geometry::scale_params(child, intent.factor); }, plan);
    if (problem) return refused(Kind::Change, std::move(*problem));
    if (plan.params.empty() && plan.transformed.empty()) {
        return refused(Kind::Change, empty);
    }
    stage_cascade(edit, plan);
    return happened(Kind::Change,
                    event::Scaled{named, intent.factor, EditMode::Cascade,
                                  plan.params.size() + plan.transformed.size()});
}

Outcome Editor::handle(const SetCanvas& intent) {
    Transaction& edit = transaction();
    const std::optional<LengthPercentage> width = present_length_percentage(intent.width);
    const std::optional<LengthPercentage> height = present_length_percentage(intent.height);
    if (width && !is_finite(*width)) {
        return refused(Kind::Change, fault::NonFiniteValue{"width"});
    }
    if (height && !is_finite(*height)) {
        return refused(Kind::Change, fault::NonFiniteValue{"height"});
    }
    if (width && numeric_value(*width) <= 0.0F) {
        return refused(Kind::Change, fault::NonPositiveCanvas{"width"});
    }
    if (height && numeric_value(*height) <= 0.0F) {
        return refused(Kind::Change, fault::NonPositiveCanvas{"height"});
    }

    const Id root = edit.root();
    std::optional<Node> payload = edit.node(root);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) {
        return refused(Kind::Change, fault::NoRootElement{});
    }

    SVGNode& element = std::get<SVGNode>(*payload);
    if (!std::holds_alternative<Container>(element.data)) {
        return refused(Kind::Change, fault::RootIsNotContainer{});
    }
    Container& container = std::get<Container>(element.data);
    if (!std::holds_alternative<Container::SVG>(container.specific)) {
        return refused(Kind::Change, fault::RootIsNotSvg{});
    }
    Container::SVG& size = std::get<Container::SVG>(container.specific);
    if (width) size.width = maybe_length_percentage(*width);
    if (height) size.height = maybe_length_percentage(*height);

    edit.update(root, std::move(*payload));
    clear_history_after_edit_ = true;
    return happened(Kind::Change, event::CanvasSet{size.width, size.height});
}
