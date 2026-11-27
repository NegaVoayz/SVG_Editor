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
#include <unordered_set>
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

constexpr std::string_view plugin_id = "svg-editor.box";
constexpr std::string_view box_type = "svg-editor.box";

struct StringHash {
    using is_transparent = void;
    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

using StringSet = std::unordered_set<std::string_view, StringHash, std::equal_to<>>;

struct BoxCreate {
    std::string id;
    LengthPercentage x;
    LengthPercentage y;
    LengthPercentage width;
    LengthPercentage height;
    std::string label;
    std::optional<Color> fill;
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
};

std::optional<NodeView> shown(ReadIntentFlow& flow, std::string_view id) {
    const Outcome outcome =
        flow.execute(ReadIntent{Show{NodeRef{SvgIdRef{std::string{id}}}}});
    if (!outcome.ok()) return std::nullopt;
    const auto* node = std::get_if<NodeView>(&outcome.view());
    return node == nullptr ? std::nullopt : std::optional<NodeView>{*node};
}

const ElementShape* shape_of(const NodeView& node) {
    const auto* shape = std::get_if<ElementShape>(&node.shape);
    return shape;
}

std::string identity_of(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    return shape == nullptr ? std::string{} : shape->identity_attr.id;
}

bool child_of(const NodeView& node, std::string_view parent) {
    if (!node.parent) return false;
    return node.parent->shape.identity_attr.id == parent;
}

std::optional<std::string> group_kind(const NodeView& node) {
    const ElementShape* shape = shape_of(node);
    if (shape == nullptr) return std::nullopt;
    const auto* container = std::get_if<ContainerShape>(&shape->data);
    if (container == nullptr) return std::nullopt;
    const auto* group = std::get_if<Container::Group>(&container->specific);
    if (group == nullptr) return std::nullopt;
    return group->data_kind;
}

std::string group_id(std::string_view anchor) { return std::string{anchor}; }
std::string rect_id(std::string_view anchor) { return std::string{anchor} + "-rect"; }
std::string label_id(std::string_view anchor) {
    return std::string{anchor} + "-label";
}

void append_outline_properties(ir::Entity& entity, const NodeView& rect) {
    const ElementShape* shape = shape_of(rect);
    if (shape == nullptr) return;
    const auto* geometry = std::get_if<Shape>(&shape->data);
    if (geometry != nullptr) {
        const auto* value = std::get_if<Shape::Rect>(&geometry->specific);
        if (value != nullptr) {
            entity.properties.push_back(ir::Property{"x", value->x});
            entity.properties.push_back(ir::Property{"y", value->y});
            entity.properties.push_back(ir::Property{"w", value->w});
            entity.properties.push_back(ir::Property{"h", value->h});
        }
    }
    if (shape->paint_attr.fill) {
        entity.properties.push_back(
            ir::Property{"fill", Paint{*shape->paint_attr.fill}});
    }
}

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

std::optional<ProjectedEntity> project_box(ir::EntityRef anchor,
                                           ReadIntentFlow& flow) {
    if (anchor.is_root()) return std::nullopt;
    const std::optional<NodeView> group = shown(flow, anchor.id);
    if (!group || !group_kind(*group) || *group_kind(*group) != "box") {
        return std::nullopt;
    }

    ir::Entity entity;
    entity.id = identity_of(*group);
    entity.type = std::string{box_type};
    entity.display_name = "box";
    entity.transform = group->transform;

    std::vector<ir::EntityId> hidden;
    if (const std::optional<NodeView> rect =
            shown(flow, rect_id(entity.id));
        rect && child_of(*rect, entity.id)) {
        hidden.push_back(rect_id(entity.id));
        append_outline_properties(entity, *rect);
    }
    if (const std::optional<NodeView> label =
            shown(flow, label_id(entity.id));
        label && child_of(*label, entity.id)) {
        hidden.push_back(label_id(entity.id));
        entity.properties.push_back(ir::Property{"label", label->text});
    }
    append_group_properties(entity, *group);
    return ProjectedEntity{std::move(entity), std::move(hidden)};
}

std::generator<std::string> brief_box(const ir::Entity& entity,
                                     ReadIntentFlow&) {
    co_yield ir::entity_details(entity);
    co_yield "(box)";
}

std::generator<std::string> brief_box_anchor(const ir::Entity& entity,
                                             ReadIntentFlow& flow) {
    const std::optional<NodeView> group = shown(flow, entity.id);
    if (group && group_kind(*group) && *group_kind(*group) == "box") {
        co_yield "(box)";
    }
}

std::optional<BoxCreate> parse_arguments(std::span<const std::string> words,
                                         std::string& error) {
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
    if (count < 6 || count > 7) {
        error = "create box takes '<id> <x> <y> <w> <h> \"label\" [fill] "
                "[in <gid>]'";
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
    const std::optional<LengthPercentage> width = length(words[3]);
    const std::optional<LengthPercentage> height = length(words[4]);
    if (!x || !y || !width || !height) return std::nullopt;

    BoxCreate box{words[0], *x, *y, *width, *height, words[5], std::nullopt,
                  parent, parent_named};
    if (count == 7) {
        std::optional<Color> fill = ir::parse_color(words[6]);
        if (!fill) {
            error = "cannot read '" + words[6] + "' as a fill";
            return std::nullopt;
        }
        box.fill = *fill;
    }
    return box;
}

std::span<const std::string> command_arguments(
    ParsedCommandView command) {
    const std::span<const std::string> arguments = command.arguments();
    return arguments.empty() ? arguments : arguments.subspan(1);
}

ir::Result success(std::string summary) {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "box";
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

CommandResult create_box(ParsedCommandView command, ir::Flow& flow) {
    std::string error;
    const std::optional<BoxCreate> box =
        parse_arguments(command_arguments(command), error);
    if (!box) return failure("parse", error);

    const std::vector<ir::Operation> operations{
        ir::CreateNode{box->id, "svg:g", box->parent, box->parent_named},
        ir::WriteProperty{{box->id, "data-kind"}, std::string{"box"}},
        ir::CreateNode{rect_id(box->id), "svg:rect",
                       ir::EntityRef::named(box->id), true},
        ir::WriteProperty{{rect_id(box->id), "x"}, box->x},
        ir::WriteProperty{{rect_id(box->id), "y"}, box->y},
        ir::WriteProperty{{rect_id(box->id), "w"}, box->width},
        ir::WriteProperty{{rect_id(box->id), "h"}, box->height},
        ir::CreateNode{label_id(box->id), "svg:text",
                       ir::EntityRef::named(box->id), true},
        ir::WriteProperty{{label_id(box->id), "x"}, box->x},
        ir::WriteProperty{{label_id(box->id), "y"}, box->y},
        ir::WriteProperty{{label_id(box->id), "content"}, box->label},
    };
    for (const ir::Operation& operation : operations) {
        if (std::optional<ir::Result> failed = run(flow, operation)) {
            return std::move(*failed);
        }
    }
    if (box->fill) {
        if (std::optional<ir::Result> failed = run(
                flow, ir::WriteProperty{{rect_id(box->id), "fill"},
                                        Paint{*box->fill}})) {
            return std::move(*failed);
        }
    }
    return success("box#" + box->id + " created");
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
        return "box#" + std::string{id} + " moved by (" + to_text(move->dx) +
               ", " + to_text(move->dy) + ")";
    }
    if (const auto* scale = std::get_if<ir::ScaleBy>(&operation)) {
        return "box#" + std::string{id} + " scaled by " +
               number_text(scale->factor);
    }
    if (std::holds_alternative<ir::Delete>(operation)) {
        return "box#" + std::string{id} + " deleted";
    }
    if (std::holds_alternative<ir::Front>(operation)) {
        return "box#" + std::string{id} + " moved to the front";
    }
    if (std::holds_alternative<ir::Back>(operation)) {
        return "box#" + std::string{id} + " moved to the back";
    }
    if (const auto* add = std::get_if<ir::AddTo>(&operation)) {
        return add->node.id + " added to box#" + std::string{id};
    }
    return "box#" + std::string{id} + " changed";
}

ir::Result structural(ir::OperationKind kind, const ir::Operation& operation,
                      const TargetContext& target, IntentFlow& intents) {
    if (kind == ir::OperationKind::Ungroup ||
        kind == ir::OperationKind::Group) {
        return failure("unsupported-operation",
                       "cannot ungroup interpreted box");
    }
    const std::optional<TreeIntent> intent = structural_intent(operation);
    if (!intent) {
        return failure("unsupported-operation",
                       "box does not support this operation");
    }
    const Outcome outcome = intents.execute(*intent);
    if (!outcome.ok()) {
        return failure("intent-refused", "the backend refused the operation");
    }
    return success(operation_summary(
        operation, target.entity ? target.entity->id : target.type));
}

std::optional<ir::Value> length_value(std::string_view text) {
    const std::optional<LengthPercentage> value = ir::parse_length(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

std::optional<ir::Value> text_value(std::string_view text) {
    return ir::Value{std::string{text}};
}

std::optional<ir::Value> paint_value(std::string_view text) {
    const std::optional<Color> value = ir::parse_color(text);
    return value ? std::optional<ir::Value>{Paint{*value}} : std::nullopt;
}

std::optional<ir::Value> number_value(std::string_view text) {
    const std::optional<float> value = ir::parse_number(text);
    return value ? std::optional<ir::Value>{static_cast<double>(*value)}
                 : std::nullopt;
}

std::optional<ir::Value> transform_value(std::string_view text) {
    if (text == "none") return ir::Value{Transform{}};
    const std::optional<Transform> value = ir::parse_transform(text);
    return value ? std::optional<ir::Value>{*value} : std::nullopt;
}

bool write_field(IntentFlow& intents, std::string_view node,
                 std::string_view name, ir::Value value) {
    return intents
        .execute(TreeIntent{SetField{
            NodeRef{SvgIdRef{std::string{node}}}, std::string{name},
            std::move(value)}})
        .ok();
}

ir::Result invalid_property(const ir::SetProperty& property,
                            std::string_view expected) {
    return failure("invalid-property",
                   "cannot read '" + property.value + "' as " + property.name +
                       ": " + std::string{expected});
}

ir::Result set_geometry(const ir::SetProperty& property,
                        std::string_view id, IntentFlow& intents) {
    const std::optional<ir::Value> value = length_value(property.value);
    if (!value) return invalid_property(property, "a length");
    const std::string_view canonical =
        property.name == "width" ? "w"
        : property.name == "height" ? "h"
                                     : property.name;
    if (!write_field(intents, rect_id(id), canonical, *value)) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("box#" + std::string{id} + " updated: " + property.name +
                   "=" + property.value);
}

ir::Result set_text(const ir::SetProperty& property, std::string_view id,
                    IntentFlow& intents) {
    if (!shown(intents, label_id(id))) {
        return failure("missing-label",
                       "box#" + std::string{id} + " has no label child");
    }
    if (!write_field(intents, label_id(id), "content", *text_value(property.value))) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("box#" + std::string{id} + " updated: text=\"" +
                   property.value + "\"");
}

ir::Result set_fill(const ir::SetProperty& property, std::string_view id,
                    IntentFlow& intents) {
    const std::optional<ir::Value> value = paint_value(property.value);
    if (!value) return invalid_property(property, "a paint");
    if (!write_field(intents, group_id(id), "fill", *value) ||
        !write_field(intents, rect_id(id), "fill", *value)) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("box#" + std::string{id} + " updated: fill=" +
                   property.value);
}

ir::Result set_group_field(const ir::SetProperty& property,
                           std::string_view id, IntentFlow& intents) {
    std::optional<ir::Value> value;
    if (property.name == "opacity") value = number_value(property.value);
    else if (property.name == "transform") value = transform_value(property.value);
    else if (property.name == "stroke") value = paint_value(property.value);
    else if (property.name == "stroke-width") value = length_value(property.value);
    else value = text_value(property.value);
    if (!value || !write_field(intents, group_id(id), property.name, *value)) {
        return failure("intent-refused", "the backend refused the property");
    }
    return success("box#" + std::string{id} + " updated: " + property.name +
                   "=" + property.value);
}

ir::Result set_property(const TargetContext& target,
                        const ir::SetProperty& property, IntentFlow& intents) {
    if (!target.entity) return failure("missing-box", "no such shape");
    const std::string& id = target.entity->id;
    if (property.name == "x" || property.name == "y" ||
        property.name == "w" || property.name == "width" ||
        property.name == "h" || property.name == "height") {
        return set_geometry(property, id, intents);
    }
    if (property.name == "text" || property.name == "content" ||
        property.name == "label") {
        return set_text(property, id, intents);
    }
    if (property.name == "fill") return set_fill(property, id, intents);
    static const StringSet fields{"class", "opacity", "transform", "stroke",
                                  "stroke-width"};
    if (fields.contains(property.name)) {
        return set_group_field(property, id, intents);
    }
    return failure("unsupported-property",
                   "box#" + id + " has no attribute " + property.name);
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
    if (!commands.add("create box",
                      "create a box backed by a group, rect and text",
                      &create_box)) {
        throw std::runtime_error("could not register create box");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    ir::TypeDescriptor descriptor{
        std::string{box_type}, "svg:g", "box",
        {
            {"x", ir::ValueKind::Length},
            {"y", ir::ValueKind::Length},
            {"w", ir::ValueKind::Length},
            {"width", ir::ValueKind::Length},
            {"h", ir::ValueKind::Length},
            {"height", ir::ValueKind::Length},
            {"label", ir::ValueKind::Text},
            {"text", ir::ValueKind::Text},
            {"fill", ir::ValueKind::Paint},
            {"class", ir::ValueKind::Text},
            {"opacity", ir::ValueKind::Number},
            {"transform", ir::ValueKind::Transform},
            {"stroke", ir::ValueKind::Paint},
            {"stroke-width", ir::ValueKind::Length},
        },
    };
    if (!data.add(DataRegistration{std::string{plugin_id},
                                   std::move(descriptor), &project_box})) {
        throw std::runtime_error("could not register the box type");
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
            std::string{plugin_id}, std::string{box_type},
            std::move(handlers)})) {
        throw std::runtime_error("could not register box operations");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_briefs(
    BriefPluginSet& briefs) {
    if (!briefs.add(BriefRegistration{
            std::string{plugin_id}, std::string{box_type}, &brief_box})) {
        throw std::runtime_error("could not register box brief");
    }
    if (!briefs.add(BriefRegistration{
            std::string{plugin_id}, std::string{"svg:g"}, &brief_box_anchor})) {
        throw std::runtime_error("could not register box anchor brief");
    }
}
