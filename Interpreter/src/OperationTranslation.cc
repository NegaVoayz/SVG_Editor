#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "Intent.hh"
#include "Operation.hh"

namespace svg_editor::interpreter::detail {

namespace {

LengthPercentage zero_length() {
    return Length{0.0F, Length::Unit::UserUnit};
}

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

using CreateFactory =
    std::optional<Create> (*)(const ir::CreateNode&, const NodeRef&);
using CreateFactories =
    std::unordered_map<std::string_view, CreateFactory, StringHash,
                       std::equal_to<>>;

std::optional<Create> rect_factory(const ir::CreateNode& value,
                                   const NodeRef& parent) {
    return Create{CreateRect{value.id, zero_length(), zero_length(),
                             zero_length(), zero_length(), std::nullopt, parent,
                             value.parent_named}};
}

std::optional<Create> circle_factory(const ir::CreateNode& value,
                                     const NodeRef& parent) {
    return Create{CreateCircle{value.id, zero_length(), zero_length(),
                               zero_length(), std::nullopt, parent,
                               value.parent_named}};
}

std::optional<Create> ellipse_factory(const ir::CreateNode& value,
                                      const NodeRef& parent) {
    return Create{CreateEllipse{value.id, zero_length(), zero_length(),
                                zero_length(), zero_length(), std::nullopt,
                                parent, value.parent_named}};
}

std::optional<Create> line_factory(const ir::CreateNode& value,
                                   const NodeRef& parent) {
    return Create{CreateLine{value.id, zero_length(), zero_length(),
                             zero_length(), zero_length(), std::nullopt, parent,
                             value.parent_named}};
}

std::optional<Create> polygon_factory(const ir::CreateNode& value,
                                      const NodeRef& parent) {
    return Create{CreatePolygon{value.id, {}, std::nullopt, parent,
                                value.parent_named}};
}

std::optional<Create> text_factory(const ir::CreateNode& value,
                                   const NodeRef& parent) {
    return Create{CreateText{value.id, zero_length(), zero_length(),
                             std::string{}, parent, value.parent_named}};
}

std::optional<Create> group_factory(const ir::CreateNode& value,
                                    const NodeRef& parent) {
    return Create{CreateGroup{value.id, parent, value.parent_named}};
}

std::optional<Create> container_factory(const ir::CreateNode& value,
                                        const NodeRef& parent,
                                        Container::Kinds kind) {
    return Create{
        CreateContainer{value.id, std::move(kind), parent, value.parent_named}};
}

std::optional<Create> defs_factory(const ir::CreateNode& value,
                                   const NodeRef& parent) {
    return container_factory(value, parent,
                             Container::Kinds{Container::Defs{}});
}

std::optional<Create> symbol_factory(const ir::CreateNode& value,
                                     const NodeRef& parent) {
    return container_factory(value, parent,
                             Container::Kinds{Container::Symbol{}});
}

std::optional<Create> switch_factory(const ir::CreateNode& value,
                                     const NodeRef& parent) {
    return container_factory(value, parent,
                             Container::Kinds{Container::Switch{}});
}

std::optional<Create> span_factory(const ir::CreateNode& value,
                                   const NodeRef& parent) {
    return Create{CreateTextContainer{value.id, Text::Kinds{Text::Span{}},
                                      parent, value.parent_named}};
}

std::optional<Create> text_path_factory(const ir::CreateNode& value,
                                        const NodeRef& parent) {
    return Create{CreateTextContainer{value.id, Text::Kinds{Text::Path{}},
                                      parent, value.parent_named}};
}

const CreateFactories& create_factories() {
    static const CreateFactories factories{
        {"svg:rect", &rect_factory},
        {"svg:circle", &circle_factory},
        {"svg:ellipse", &ellipse_factory},
        {"svg:line", &line_factory},
        {"svg:polygon", &polygon_factory},
        {"svg:text", &text_factory},
        {"svg:g", &group_factory},
        {"svg:defs", &defs_factory},
        {"svg:symbol", &symbol_factory},
        {"svg:switch", &switch_factory},
        {"svg:tspan", &span_factory},
        {"svg:textPath", &text_path_factory},
    };
    return factories;
}

std::optional<NodeRef> backend_ref(const ir::EntityRef& reference) {
    if (reference.is_root()) return NodeRef{RootRef{}};
    if (reference.id.empty()) return std::nullopt;
    return NodeRef{SvgIdRef{reference.id}};
}

EditTarget edit_target(ir::EditTarget target) {
    static constexpr std::array<EditTarget, 3> targets{
        EditTarget::Default, EditTarget::Transform, EditTarget::Params};
    return targets[static_cast<std::size_t>(target)];
}

EditScope edit_scope(ir::EditScope scope) {
    static constexpr std::array<EditScope, 3> scopes{
        EditScope::Default, EditScope::Cascade, EditScope::Restrict};
    return scopes[static_cast<std::size_t>(scope)];
}

std::optional<Intent> named_intent(ir::EntityRef reference,
                                   auto build) {
    const std::optional<NodeRef> node = backend_ref(reference);
    if (!node) return std::nullopt;
    return std::optional<Intent>{Intent{build(*node)}};
}

struct OperationTranslator {
    std::optional<Intent> operator()(const ir::CreateNode& value) const {
        const std::optional<NodeRef> parent = backend_ref(value.parent);
        if (!parent) return std::nullopt;
        const auto factory = create_factories().find(value.type);
        if (factory == create_factories().end()) return std::nullopt;
        std::optional<Create> created = factory->second(value, *parent);
        if (!created) return std::nullopt;
        return Intent{std::move(*created)};
    }

    std::optional<Intent> operator()(const ir::Delete& value) const {
        return named_intent(value.node,
                            [](const NodeRef& node) { return Delete{node}; });
    }

    std::optional<Intent> operator()(const ir::Move& value) const {
        return named_intent(
            value.node, [&value](const NodeRef& node) {
                return Move{node, value.dx, value.dy,
                            edit_target(value.target),
                            edit_scope(value.scope)};
            });
    }

    std::optional<Intent> operator()(const ir::ScaleBy& value) const {
        return named_intent(
            value.node, [&value](const NodeRef& node) {
                return ScaleBy{node, value.factor,
                               edit_target(value.target),
                               edit_scope(value.scope)};
            });
    }

    std::optional<Intent> operator()(const ir::Group& value) const {
        std::vector<NodeRef> nodes;
        nodes.reserve(value.nodes.size());
        for (const ir::EntityRef& node : value.nodes) {
            const std::optional<NodeRef> mapped = backend_ref(node);
            if (!mapped) return std::nullopt;
            nodes.push_back(*mapped);
        }
        return Intent{Group{value.id, std::move(nodes)}};
    }

    std::optional<Intent> operator()(const ir::Ungroup& value) const {
        return named_intent(value.node,
                            [](const NodeRef& node) { return Ungroup{node}; });
    }

    std::optional<Intent> operator()(const ir::AddTo& value) const {
        const std::optional<NodeRef> parent = backend_ref(value.parent);
        const std::optional<NodeRef> node = backend_ref(value.node);
        if (!parent || !node) return std::nullopt;
        return Intent{AddTo{*parent, *node}};
    }

    std::optional<Intent> operator()(const ir::Front& value) const {
        return named_intent(value.node,
                            [](const NodeRef& node) { return Front{node}; });
    }

    std::optional<Intent> operator()(const ir::Back& value) const {
        return named_intent(value.node,
                            [](const NodeRef& node) { return Back{node}; });
    }

    std::optional<Intent> operator()(const ir::SetProperty&) const {
        return std::nullopt;
    }
    std::optional<Intent> operator()(const ir::ReadProperty&) const {
        return std::nullopt;
    }
    std::optional<Intent> operator()(const ir::WriteProperty&) const {
        return std::nullopt;
    }
    std::optional<Intent> operator()(const ir::Undo&) const {
        return Intent{Undo{}};
    }
    std::optional<Intent> operator()(const ir::Redo&) const {
        return Intent{Redo{}};
    }
    std::optional<Intent> operator()(const ir::Checkout& value) const {
        return Intent{Checkout{value.commit, value.limit}};
    }
    std::optional<Intent> operator()(const ir::SetCanvas& value) const {
        return Intent{SetCanvas{value.width, value.height}};
    }
    std::optional<Intent> operator()(const ir::Init& value) const {
        return Intent{Init{value.width, value.height}};
    }

    std::optional<Intent> operator()(const ir::Show& value) const {
        return named_intent(value.node,
                            [](const NodeRef& node) { return Show{node}; });
    }
    std::optional<Intent> operator()(const ir::ShowChildren& value) const {
        return named_intent(
            value.node,
            [](const NodeRef& node) { return ShowChildren{node}; });
    }
    std::optional<Intent> operator()(const ir::ShowHistory& value) const {
        return Intent{ShowHistory{value.limit}};
    }
    std::optional<Intent> operator()(const ir::Read& value) const {
        return Intent{Read{value.path}};
    }
    std::optional<Intent> operator()(const ir::Save& value) const {
        return Intent{Save{value.path}};
    }
    std::optional<Intent> operator()(const ir::HasChanged& value) const {
        return named_intent(
            value.node,
            [](const NodeRef& node) { return HasChanged{node}; });
    }
    std::optional<Intent> operator()(const ir::Brief&) const {
        return std::nullopt;
    }
    std::optional<Intent> operator()(const ir::ListDirectory&) const {
        return Intent{ListDirectory{}};
    }
};

}  // namespace

std::optional<Intent> translate_operation(const ir::Operation& operation) {
    return std::visit(OperationTranslator{}, operation);
}

}  // namespace svg_editor::interpreter::detail
