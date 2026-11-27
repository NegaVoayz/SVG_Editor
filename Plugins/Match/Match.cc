#include <cstddef>
#include <cstdint>
#include <functional>
#include <generator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "InterpreterApi.hh"
#include "Brief.hh"
#include "OperationValues.hh"
#include "Plugin.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::interpreter;

constexpr std::string_view plugin_id = "svg-editor.match";
constexpr std::string_view match_type = "svg-editor.match";

struct MatchCreate {
    std::string id;
    LengthPercentage x;
    LengthPercentage y;
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
};

LengthPercentage user_length(float value) {
    return Length{value, Length::Unit::UserUnit};
}

LengthPercentage negated(const LengthPercentage& value) {
    return std::visit(
        [](const auto& item) -> LengthPercentage {
            using T = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<T, Length>) {
                return Length{-item.value, item.unit};
            } else {
                return Percentage{-item.value};
            }
        },
        value);
}

std::optional<NodeView> shown(ReadIntentFlow& flow, std::string_view id) {
    const Outcome outcome =
        flow.execute(ReadIntent{Show{NodeRef{SvgIdRef{std::string{id}}}}});
    if (!outcome.ok()) return std::nullopt;
    const auto* node = std::get_if<NodeView>(&outcome.view());
    return node == nullptr ? std::nullopt : std::optional<NodeView>{*node};
}

const ElementShape* shape_of(const NodeView& node) {
    return std::get_if<ElementShape>(&node.shape);
}

std::string identity_of(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    return shape == nullptr ? std::string{} : shape->identity_attr.id;
}

bool child_of(const NodeView& node, std::string_view parent) {
    return node.parent &&
           node.parent->shape.identity_attr.id == parent;
}

std::optional<std::string> group_kind(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    if (shape == nullptr) return std::nullopt;
    const auto* container = std::get_if<ContainerShape>(&shape->data);
    if (container == nullptr) return std::nullopt;
    const auto* group = std::get_if<Container::Group>(&container->specific);
    return group == nullptr ? std::nullopt
                            : std::optional<std::string>{group->data_kind};
}

std::string head_id(std::string_view id) { return std::string{id} + "-head"; }
std::string body_id(std::string_view id) { return std::string{id} + "-body"; }

void append_group_properties(ir::Entity& entity, const NodeView& group) {
    const ElementShape* shape = shape_of(group);
    if (shape == nullptr) return;
    if (!shape->identity_attr.class_.empty()) {
        entity.properties.push_back(
            ir::Property{"class", shape->identity_attr.class_});
    }
    if (shape->paint_attr.opacity) {
        entity.properties.push_back(
            ir::Property{"opacity", static_cast<double>(*shape->paint_attr.opacity)});
    }
}

void append_head(ir::Entity& entity, const NodeView& head) {
    const ElementShape* shape = shape_of(head);
    if (shape == nullptr) return;
    const auto* geometry = std::get_if<Shape>(&shape->data);
    if (geometry == nullptr) return;
    const auto* circle = std::get_if<Shape::Circle>(&geometry->specific);
    if (circle != nullptr) {
        entity.properties.push_back(ir::Property{"head-radius", circle->r});
    }
}

void append_body(ir::Entity& entity, const NodeView& body) {
    const ElementShape* shape = shape_of(body);
    if (shape == nullptr) return;
    const auto* geometry = std::get_if<Shape>(&shape->data);
    if (geometry == nullptr) return;
    const auto* rect = std::get_if<Shape::Rect>(&geometry->specific);
    if (rect != nullptr) {
        entity.properties.push_back(ir::Property{"body-length", rect->h});
    }
}

std::optional<ProjectedEntity> project_match(ir::EntityRef anchor,
                                             ReadIntentFlow& flow) {
    if (anchor.is_root()) return std::nullopt;
    const std::optional<NodeView> group = shown(flow, anchor.id);
    if (!group || !group_kind(*group) || *group_kind(*group) != "match") {
        return std::nullopt;
    }
    ir::Entity entity;
    entity.id = identity_of(*group);
    entity.type = std::string{match_type};
    entity.display_name = "match";
    entity.transform = group->transform;

    std::vector<ir::EntityId> hidden;
    if (const std::optional<NodeView> head = shown(flow, head_id(entity.id));
        head && child_of(*head, entity.id)) {
        hidden.push_back(head_id(entity.id));
        append_head(entity, *head);
    }
    if (const std::optional<NodeView> body = shown(flow, body_id(entity.id));
        body && child_of(*body, entity.id)) {
        hidden.push_back(body_id(entity.id));
        append_body(entity, *body);
    }
    append_group_properties(entity, *group);
    return ProjectedEntity{std::move(entity), std::move(hidden)};
}

std::generator<std::string> brief_match(const ir::Entity& entity,
                                       ReadIntentFlow&) {
    co_yield ir::entity_details(entity);
    co_yield "(match)";
}

std::generator<std::string> brief_match_anchor(const ir::Entity& entity,
                                               ReadIntentFlow& flow) {
    const std::optional<NodeView> group = shown(flow, entity.id);
    if (group && group_kind(*group) && *group_kind(*group) == "match") {
        co_yield "(match)";
    }
}

std::optional<MatchCreate> parse_arguments(
    std::span<const std::string> words, std::string& error) {
    std::size_t count = words.size();
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
    if (count >= 2 && words[count - 2] == "in") {
        parent = words.back() == "/"
                     ? ir::EntityRef::root()
                     : ir::EntityRef::named(words.back());
        parent_named = true;
        count -= 2;
    }
    if (count != 3) {
        error = "create match takes '<id> <x> <y> [in <gid>]'";
        return std::nullopt;
    }
    const auto length = [&](std::string_view word)
        -> std::optional<LengthPercentage> {
        const std::optional<LengthPercentage> parsed = ir::parse_length(word);
        if (!parsed) error = "cannot read '" + std::string{word} + "' as a length";
        return parsed;
    };
    const std::optional<LengthPercentage> x = length(words[1]);
    const std::optional<LengthPercentage> y = length(words[2]);
    if (!x || !y) return std::nullopt;
    return MatchCreate{words[0], *x, *y, parent, parent_named};
}

std::span<const std::string> command_arguments(ParsedCommandView command) {
    const std::span<const std::string> arguments = command.arguments();
    return arguments.empty() ? arguments : arguments.subspan(1);
}

ir::Result success(std::string summary) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "match";
    report.summary = std::move(summary);
    return ir::Result{report.kind, std::move(report)};
}

ir::Result failure(std::string code, std::string message) {
    return ir::Result{ir::ResultKind::Change,
                      ir::Failure{std::string{plugin_id}, std::move(code),
                                  std::move(message)}};
}

std::optional<ir::Result> run(ir::Flow& flow, ir::Operation operation) {
    ir::Result result = flow.execute(std::move(operation));
    if (!result.ok()) return result;
    return std::nullopt;
}

CommandResult create_match(ParsedCommandView command, ir::Flow& flow) {
    std::string error;
    const std::optional<MatchCreate> match =
        parse_arguments(command_arguments(command), error);
    if (!match) return failure("parse", error);

    const Color red{Color::Named{Color::NamedColorId::Red}};
    const Color yellow{Color::Named{Color::NamedColorId::Yellow}};
    const std::vector<ir::Operation> operations{
        ir::CreateNode{match->id, "svg:g", match->parent, match->parent_named},
        ir::WriteProperty{{match->id, "data-kind"}, std::string{"match"}},
        ir::WriteProperty{{match->id, "transform"},
                          translated(match->x, match->y)},
        ir::CreateNode{head_id(match->id), "svg:circle",
                       ir::EntityRef::named(match->id), true},
        ir::WriteProperty{{head_id(match->id), "cx"}, user_length(0.0F)},
        ir::WriteProperty{{head_id(match->id), "cy"}, user_length(0.0F)},
        ir::WriteProperty{{head_id(match->id), "r"}, user_length(1.0F)},
        ir::WriteProperty{{head_id(match->id), "fill"}, Paint{red}},
        ir::CreateNode{body_id(match->id), "svg:rect",
                       ir::EntityRef::named(match->id), true},
        ir::WriteProperty{{body_id(match->id), "x"}, user_length(-0.5F)},
        ir::WriteProperty{{body_id(match->id), "y"}, user_length(-3.0F)},
        ir::WriteProperty{{body_id(match->id), "w"}, user_length(1.0F)},
        ir::WriteProperty{{body_id(match->id), "h"}, user_length(3.0F)},
        ir::WriteProperty{{body_id(match->id), "fill"}, Paint{yellow}},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = run(flow, operation)) {
            return std::move(*failed);
        }
    }
    return success("match#" + match->id + " created");
}

std::optional<TreeIntent> structural_intent(const ir::Operation& operation) {
    return std::visit(
        [](const auto& value) -> std::optional<TreeIntent> {
            using T = std::remove_cvref_t<decltype(value)>;
            const auto ref = [](const ir::EntityRef& entity) {
                return entity.is_root() ? NodeRef{RootRef{}}
                                        : NodeRef{SvgIdRef{entity.id}};
            };
            if constexpr (std::is_same_v<T, ir::Move>) {
                return TreeIntent{Move{ref(value.node), value.dx, value.dy}};
            } else if constexpr (std::is_same_v<T, ir::ScaleBy>) {
                return TreeIntent{ScaleBy{ref(value.node), value.factor}};
            } else if constexpr (std::is_same_v<T, ir::Delete>) {
                return TreeIntent{Delete{ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::Front>) {
                return TreeIntent{Front{ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::Back>) {
                return TreeIntent{Back{ref(value.node)}};
            } else if constexpr (std::is_same_v<T, ir::AddTo>) {
                return TreeIntent{AddTo{ref(value.parent), ref(value.node)}};
            } else {
                return std::nullopt;
            }
        },
        operation);
}

std::string operation_summary(const ir::Operation& operation,
                              std::string_view id) {
    if (const auto* move = std::get_if<ir::Move>(&operation)) {
        return "match#" + std::string{id} + " moved by (" + to_text(move->dx) +
               ", " + to_text(move->dy) + ")";
    }
    if (const auto* scale = std::get_if<ir::ScaleBy>(&operation)) {
        return "match#" + std::string{id} + " scaled by " +
               number_text(scale->factor);
    }
    if (std::holds_alternative<ir::Delete>(operation)) {
        return "match#" + std::string{id} + " deleted";
    }
    if (std::holds_alternative<ir::Front>(operation)) {
        return "match#" + std::string{id} + " moved to the front";
    }
    if (std::holds_alternative<ir::Back>(operation)) {
        return "match#" + std::string{id} + " moved to the back";
    }
    if (const auto* add = std::get_if<ir::AddTo>(&operation)) {
        return add->node.id + " added to match#" + std::string{id};
    }
    return "match#" + std::string{id} + " changed";
}

ir::Result structural(ir::OperationKind kind, const ir::Operation& operation,
                      const TargetContext& target, IntentFlow& intents) {
    if (kind == ir::OperationKind::Ungroup ||
        kind == ir::OperationKind::Group) {
        return failure("unsupported-operation",
                       "cannot ungroup interpreted match");
    }
    const std::optional<TreeIntent> intent = structural_intent(operation);
    if (!intent) {
        return failure("unsupported-operation",
                       "match does not support this operation");
    }
    const Outcome outcome = intents.execute(*intent);
    if (!outcome.ok()) {
        return failure("intent-refused", "the backend refused the operation");
    }
    return success(operation_summary(
        operation, target.entity ? target.entity->id : target.type));
}

bool write_field(IntentFlow& intents, std::string_view node,
                 std::string_view name, ir::Value value) {
    return intents
        .execute(TreeIntent{SetField{
            NodeRef{SvgIdRef{std::string{node}}}, std::string{name},
            std::move(value)}})
        .ok();
}

ir::Result set_head_radius(const ir::SetProperty& property,
                           std::string_view id, IntentFlow& intents) {
    const std::optional<LengthPercentage> length =
        ir::parse_length(property.value);
    if (!length || numeric_value(*length) <= 0.0F) {
        return failure("invalid-size",
                       property.name + " must be greater than zero");
    }
    if (!write_field(intents, head_id(id), "r", *length)) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("match#" + std::string{id} + " updated: " + property.name +
                   "=" + property.value);
}

ir::Result set_body_length(const ir::SetProperty& property,
                           std::string_view id, IntentFlow& intents) {
    const std::optional<LengthPercentage> length =
        ir::parse_length(property.value);
    if (!length || numeric_value(*length) <= 0.0F) {
        return failure("invalid-size",
                       property.name + " must be greater than zero");
    }
    if (!write_field(intents, body_id(id), "y", negated(*length)) ||
        !write_field(intents, body_id(id), "h", *length)) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("match#" + std::string{id} + " updated: " + property.name +
                   "=" + property.value);
}

ir::Result set_class(const ir::SetProperty& property, std::string_view id,
                     IntentFlow& intents) {
    if (!write_field(intents, id, "class", std::string{property.value})) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("match#" + std::string{id} + " updated: class=" +
                   property.value);
}

ir::Result set_opacity(const ir::SetProperty& property, std::string_view id,
                       IntentFlow& intents) {
    const std::optional<float> value = ir::parse_number(property.value);
    if (!value ||
        !write_field(intents, id, "opacity", static_cast<double>(*value))) {
        return failure("invalid-opacity",
                       "cannot read '" + property.value + "' as opacity");
    }
    return success("match#" + std::string{id} + " updated: opacity=" +
                   property.value);
}

ir::Result set_property(const TargetContext& target,
                        const ir::SetProperty& property, IntentFlow& intents) {
    if (!target.entity) return failure("missing-match", "no such shape");
    const std::string& id = target.entity->id;
    if (property.name == "head-radius") {
        return set_head_radius(property, id, intents);
    }
    if (property.name == "body-length") {
        return set_body_length(property, id, intents);
    }
    if (property.name == "class") return set_class(property, id, intents);
    if (property.name == "opacity") return set_opacity(property, id, intents);
    return failure("unsupported-property",
                   "match#" + id + " has no attribute " + property.name);
}

ir::Result operate(ir::OperationKind kind, const ir::Operation& operation,
                   const TargetContext& target, IntentFlow& intents) {
    if (const auto* property = std::get_if<ir::SetProperty>(&operation)) {
        return set_property(target, *property, intents);
    }
    return structural(kind, operation, target, intents);
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_commands(
    svg_editor::plugin::CommandSet& commands) {
    if (!commands.add("create match",
                      "create a red-headed match with a yellow body",
                      &create_match)) {
        throw std::runtime_error("could not register create match");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    ir::TypeDescriptor descriptor{
        std::string{match_type}, "svg:g", "match",
        {
            {"head-radius", ir::ValueKind::Length},
            {"body-length", ir::ValueKind::Length},
            {"class", ir::ValueKind::Text},
            {"opacity", ir::ValueKind::Number},
        },
    };
    if (!data.add(DataRegistration{std::string{plugin_id},
                                   std::move(descriptor), &project_match})) {
        throw std::runtime_error("could not register the match type");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    std::vector<TypeOperationRegistration> handlers{
        {ir::OperationKind::Move, &operate},
        {ir::OperationKind::Scale, &operate},
        {ir::OperationKind::Delete, &operate},
        {ir::OperationKind::Group, &operate},
        {ir::OperationKind::Ungroup, &operate},
        {ir::OperationKind::AddTo, &operate},
        {ir::OperationKind::Front, &operate},
        {ir::OperationKind::Back, &operate},
        {ir::OperationKind::SetProperty, &operate},
    };
    if (!operations.add(OperationRegistration{
            std::string{plugin_id}, std::string{match_type},
            std::move(handlers)})) {
        throw std::runtime_error("could not register match operations");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    BriefPluginSet& briefs) {
    if (!briefs.add(BriefRegistration{
            std::string{plugin_id}, std::string{match_type}, &brief_match})) {
        throw std::runtime_error("could not register match brief");
    }
    if (!briefs.add(BriefRegistration{
            std::string{plugin_id}, std::string{"svg:g"},
            &brief_match_anchor})) {
        throw std::runtime_error("could not register match anchor brief");
    }
}
