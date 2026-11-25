#include <expected>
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
#include "OperationValues.hh"
#include "Plugin.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::interpreter;

constexpr std::string_view plugin_id = "svg-editor.box";
constexpr std::string_view box_type = "svg-editor.box";
constexpr std::string_view create_phrase = "create box";

struct BoxParts {
    Id group = no_id;
    Id rect = no_id;
    Id label = no_id;
    std::string id;
};

struct BoxCreate {
    std::string id;
    LengthPercentage x, y, width, height;
    std::string label;
    std::optional<Color> fill;
    operation::EntityRef parent;
    bool parent_named = false;
};

std::optional<BoxParts> parts(BackendSession& session, Id group) {
    const std::optional<Node> payload = session.node(group);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    const SVGNode& element = std::get<SVGNode>(*payload);
    if (!std::holds_alternative<Container>(element.data)) return std::nullopt;
    const Container& container = std::get<Container>(element.data);
    if (!std::holds_alternative<Container::Group>(container.specific) ||
        std::get<Container::Group>(container.specific).data_kind != "box") {
        return std::nullopt;
    }

    const std::string& id = element.identity_attr.id;
    const std::optional<Id> rect_candidate = session.find(id + "-rect");
    const std::optional<Id> label_candidate = session.find(id + "-label");
    const std::optional<Id> rect =
        rect_candidate && session.parent(*rect_candidate) == group ? rect_candidate
                                                                    : std::nullopt;
    const std::optional<Id> label =
        label_candidate && session.parent(*label_candidate) == group ? label_candidate
                                                                      : std::nullopt;
    return BoxParts{group, rect.value_or(no_id), label.value_or(no_id), id};
}

std::string text_content(BackendSession& session, Id node) {
    std::string text;
    for (const Id child : session.children(node)) {
        const std::optional<Node> payload = session.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            text += std::get<PlainText>(*payload).content;
        }
    }
    return text;
}

std::optional<ProjectedEntity> project_box(Id node, BackendSession& session) {
    const std::optional<BoxParts> box = parts(session, node);
    if (!box) return std::nullopt;
    const std::optional<Node> group_payload = session.node(box->group);
    if (!group_payload || !std::holds_alternative<SVGNode>(*group_payload)) {
        return std::nullopt;
    }
    const SVGNode& group = std::get<SVGNode>(*group_payload);
    ir::Entity entity;
    entity.id = box->id;
    entity.type = std::string{box_type};
    entity.display_name = "box";
    entity.transform = session.transform(box->group);

    std::vector<Id> hidden;
    if (box->rect != no_id) hidden.push_back(box->rect);
    if (box->label != no_id) hidden.push_back(box->label);

    const std::optional<Node> rect_payload =
        box->rect == no_id ? std::nullopt : session.node(box->rect);
    if (rect_payload && std::holds_alternative<SVGNode>(*rect_payload)) {
        const SVGNode& rect = std::get<SVGNode>(*rect_payload);
        if (std::holds_alternative<Shape>(rect.data) &&
            std::holds_alternative<Shape::Rect>(std::get<Shape>(rect.data).specific)) {
            const Shape::Rect& geometry =
                std::get<Shape::Rect>(std::get<Shape>(rect.data).specific);
            entity.properties.push_back(ir::Property{"x", geometry.x});
            entity.properties.push_back(ir::Property{"y", geometry.y});
            entity.properties.push_back(ir::Property{"w", geometry.w});
            entity.properties.push_back(ir::Property{"h", geometry.h});
            if (rect.paint_attr.fill) {
                entity.properties.push_back(ir::Property{"fill", *rect.paint_attr.fill});
            }
        }
    }
    if (box->label != no_id) {
        entity.properties.push_back(
            ir::Property{"label", text_content(session, box->label)});
    }
    if (!group.identity_attr.class_.empty()) {
        entity.properties.push_back(ir::Property{"class", group.identity_attr.class_});
    }
    if (group.paint_attr.opacity) {
        entity.properties.push_back(
            ir::Property{"opacity", static_cast<double>(*group.paint_attr.opacity)});
    }
    return ProjectedEntity{std::move(entity), std::move(hidden)};
}

std::optional<BoxCreate> parse_box_args(std::span<const std::string> arguments,
                                        std::string& error) {
    std::size_t value_count = arguments.size();
    operation::EntityRef parent = operation::EntityRef::root();
    bool parent_named = false;
    if (value_count >= 2 && arguments[value_count - 2] == "in") {
        parent = operation::EntityRef::named(arguments.back());
        if (parent.id == "/") parent = operation::EntityRef::root();
        parent_named = true;
        value_count -= 2;
    }
    if (value_count < 6 || value_count > 7) {
        error =
            "create box takes '<id> <x> <y> <w> <h> \"label\" [fill] [in <gid>]'";
        return std::nullopt;
    }

    const auto length = [&error](const std::string& word) -> std::optional<LengthPercentage> {
        const std::optional<LengthPercentage> parsed = operation::parse_length(word);
        if (!parsed) {
            error = "cannot read '" + word + "' as a length";
        }
        return parsed;
    };
    const std::optional<LengthPercentage> x = length(arguments[1]);
    const std::optional<LengthPercentage> y = length(arguments[2]);
    const std::optional<LengthPercentage> width = length(arguments[3]);
    const std::optional<LengthPercentage> height = length(arguments[4]);
    if (!x || !y || !width || !height) return std::nullopt;

    BoxCreate box{arguments[0], *x, *y, *width, *height, arguments[5], std::nullopt, parent,
                  parent_named};
    if (value_count == 7) {
        const std::optional<Color> fill = operation::parse_color(arguments[6]);
        if (!fill) {
            error = "cannot read '" + arguments[6] + "' as a fill";
            return std::nullopt;
        }
        box.fill = *fill;
    }
    return box;
}

std::expected<operation::ExtensionOperation, ir::Failure> parse_create_box(
    ParsedOperationView parsed) {
    std::string error;
    if (!parse_box_args(parsed.arguments, error)) {
        return std::unexpected(ir::Failure{std::string{plugin_id}, "parse", error});
    }
    return operation::ExtensionOperation{
        std::string{box_type}, std::string{create_phrase},
        std::vector<std::string>{parsed.arguments.begin(), parsed.arguments.end()}};
}

PluginResult create_box(const operation::ExtensionOperation& extension,
                        BackendSession&) {
    std::string error;
    const std::optional<BoxCreate> box = parse_box_args(extension.arguments, error);
    if (!box) {
        return PluginResult::refused(ir::Failure{std::string{plugin_id}, "parse", error});
    }
    std::vector<TreeChangeIntent> edits{
        Create{CreateGroup{box->id, box->parent.is_root() ? NodeRef{RootRef{}}
                                                        : NodeRef{SvgIdRef{box->parent.id}},
                          box->parent_named}},
        SetModelKind{SvgIdRef{box->id}, "box"},
        Create{CreateRect{box->id + "-rect", box->x, box->y, box->width, box->height,
                          box->fill, SvgIdRef{box->id}, true}},
        Create{CreateText{box->id + "-label", box->x, box->y, box->label,
                          SvgIdRef{box->id}, true}},
    };
    return PluginResult::translated(std::move(edits), "box#" + box->id + " created");
}

std::string attribute_name(const Set& set) {
    return std::visit([](const auto& attribute) { return std::string{attribute.name}; }, set);
}

std::string attribute_summary(const Set& set, const std::string& name) {
    return std::visit(
        [&](const auto& attribute) -> std::string {
            using T = std::remove_cvref_t<decltype(attribute)>;
            if constexpr (std::is_same_v<T, SetText> || std::is_same_v<T, SetContent>) {
                return "text=\"" + attribute.value + "\"";
            } else if constexpr (requires { to_text(attribute.value); }) {
                return name + "=" + to_text(attribute.value);
            } else {
                return name;
            }
        },
        set);
}

Set retarget(const Set& set, NodeRef target) {
    return std::visit(
        [&](const auto& attribute) -> Set {
            auto changed = attribute;
            changed.node = target;
            return Set{changed};
        },
        set);
}

PluginResult interpret_set(const Intent& intent, BackendSession& session, Id group) {
    if (!std::holds_alternative<Set>(intent)) return PluginResult::pass();
    const Set& set = std::get<Set>(intent);
    const std::optional<BoxParts> box = parts(session, group);
    if (!box) return PluginResult::pass();

    const std::string attribute = attribute_name(set);
    const NodeRef group_ref = SvgIdRef{box->id};
    const NodeRef rect_ref = SvgIdRef{box->id + "-rect"};
    const NodeRef label_ref = SvgIdRef{box->id + "-label"};
    std::vector<TreeChangeIntent> edits;
    if (attribute == "x" || attribute == "y" || attribute == "w" || attribute == "width" ||
        attribute == "h" || attribute == "height") {
        if (box->rect == no_id) {
            return PluginResult::refused(ir::Failure{
                std::string{plugin_id}, "missing-outline",
                "box#" + box->id + " has no outline child"});
        }
        edits.push_back(retarget(set, rect_ref));
    } else if (attribute == "text" || attribute == "content" || attribute == "label") {
        if (box->label == no_id) {
            return PluginResult::refused(ir::Failure{
                std::string{plugin_id}, "missing-label",
                "box#" + box->id + " has no label child"});
        }
        edits.push_back(retarget(set, label_ref));
    } else if (attribute == "fill") {
        if (box->rect == no_id) {
            return PluginResult::refused(ir::Failure{
                std::string{plugin_id}, "missing-outline",
                "box#" + box->id + " has no outline child"});
        }
        edits.push_back(retarget(set, group_ref));
        edits.push_back(retarget(set, rect_ref));
    } else if (attribute == "transform" || attribute == "opacity" || attribute == "class" ||
               attribute == "stroke" || attribute == "stroke-width") {
        edits.push_back(retarget(set, group_ref));
    } else {
        return PluginResult::refused(ir::Failure{
            std::string{plugin_id}, "unsupported-property",
            "box#" + box->id + " has no attribute " + attribute});
    }
    return PluginResult::translated(
        std::move(edits),
        "box#" + box->id + " updated: " + attribute_summary(set, attribute));
}

PluginResult intercept(const Intent& intent, BackendSession& session, Id anchor) {
    const PluginResult property = interpret_set(intent, session, anchor);
    if (property.disposition != Disposition::Pass) return property;

    const std::optional<BoxParts> box = parts(session, anchor);
    if (!box) return PluginResult::pass();
    auto translated = [](TreeChangeIntent edit, std::string summary) {
        return PluginResult::translated({std::move(edit)}, std::move(summary));
    };

    if (std::holds_alternative<Move>(intent)) {
        const Move& move = std::get<Move>(intent);
        return translated(
            move, "box#" + box->id + " moved by (" + to_text(move.dx) + ", " +
                      to_text(move.dy) + ")");
    }
    if (std::holds_alternative<ScaleBy>(intent)) {
        const ScaleBy& scale = std::get<ScaleBy>(intent);
        return translated(scale, "box#" + box->id + " scaled by " +
                                     number_text(scale.factor));
    }
    if (std::holds_alternative<Delete>(intent)) {
        return translated(std::get<Delete>(intent), "box#" + box->id + " deleted");
    }
    if (std::holds_alternative<Front>(intent)) {
        return translated(std::get<Front>(intent),
                          "box#" + box->id + " moved to the front");
    }
    if (std::holds_alternative<Back>(intent)) {
        return translated(std::get<Back>(intent), "box#" + box->id + " moved to the back");
    }
    if (std::holds_alternative<AddTo>(intent)) {
        const AddTo& add = std::get<AddTo>(intent);
        const bool moving_box = std::holds_alternative<SvgIdRef>(add.node) &&
                                std::get<SvgIdRef>(add.node).name == box->id;
        if (moving_box) {
            return translated(add, "box#" + box->id + " moved to the end of its parent");
        }
        std::string child = "node";
        if (std::holds_alternative<SvgIdRef>(add.node)) {
            child = std::get<SvgIdRef>(add.node).name;
        }
        return translated(add, child + " added to box#" + box->id);
    }
    if (std::holds_alternative<Create>(intent)) {
        const Create& create = std::get<Create>(intent);
        const std::string child =
            std::visit([](const auto& value) { return value.id; }, create);
        return translated(create, child + " created in box#" + box->id);
    }
    if (std::holds_alternative<Group>(intent)) {
        const Group& group = std::get<Group>(intent);
        return translated(group, "box#" + box->id + " added to group " + group.id);
    }
    if (std::holds_alternative<Ungroup>(intent)) {
        return PluginResult::refused(ir::Failure{
            std::string{plugin_id}, "unsupported-operation",
            "cannot ungroup interpreted box"});
    }
    // History, file, canvas, zoom and ordinary views pass through.
    return PluginResult::pass();
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    ir::TypeDescriptor descriptor{
        std::string{box_type},
        "box",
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
        },
    };
    if (!data.add(DataRegistration{std::string{plugin_id}, std::move(descriptor), &project_box})) {
        throw std::runtime_error("could not register the box type");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    OperationRegistration registration{
        std::string{plugin_id},
        std::string{box_type},
        ExtensionDeclaration{std::string{create_phrase},
                             "create a box backed by a group, rect and text",
                             &parse_create_box, &create_box},
        &intercept,
    };
    if (!operations.add(std::move(registration))) {
        throw std::runtime_error("could not register box operations");
    }
}
