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
#include "Plugin.hh"

namespace {

using namespace svg_editor;
using namespace svg_editor::interpreter;

constexpr std::string_view plugin_id = "svg-editor.box";
constexpr std::string_view box_type = "svg-editor.box";

std::optional<Id> marked_box(BackendSession& session, const NodeRef& reference) {
    std::optional<Id> id;
    if (std::holds_alternative<RootRef>(reference)) {
        id = session.root();
    } else if (std::holds_alternative<HandleRef>(reference)) {
        id = std::get<HandleRef>(reference).id;
    } else {
        id = session.find(std::get<SvgIdRef>(reference).name);
    }
    if (!id) return std::nullopt;
    const std::optional<Node> payload = session.node(*id);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    const SVGNode& element = std::get<SVGNode>(*payload);
    if (!std::holds_alternative<Container>(element.data)) return std::nullopt;
    const Container& container = std::get<Container>(element.data);
    if (!std::holds_alternative<Container::Group>(container.specific)) return std::nullopt;
    if (std::get<Container::Group>(container.specific).data_kind != "box") return std::nullopt;
    return id;
}

struct BoxParts {
    Id group = no_id;
    Id rect = no_id;
    Id label = no_id;
    std::string id;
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
    const std::optional<Id> rect = session.find(id + "-rect");
    const std::optional<Id> label = session.find(id + "-label");
    if (!rect || !label) return std::nullopt;
    return BoxParts{group, *rect, *label, id};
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
    const std::optional<Node> group_payload = node == no_id ? std::nullopt : session.node(box->group);
    const std::optional<Node> rect_payload = session.node(box->rect);
    if (!group_payload || !rect_payload || !std::holds_alternative<SVGNode>(*rect_payload)) {
        return std::nullopt;
    }
    const SVGNode& group = std::get<SVGNode>(*group_payload);
    const SVGNode& rect = std::get<SVGNode>(*rect_payload);
    if (!std::holds_alternative<Shape>(rect.data) ||
        !std::holds_alternative<Shape::Rect>(std::get<Shape>(rect.data).specific)) {
        return std::nullopt;
    }

    const Shape::Rect& geometry = std::get<Shape::Rect>(std::get<Shape>(rect.data).specific);
    ir::Entity entity;
    entity.id = box->id;
    entity.type = std::string{box_type};
    entity.display_name = "box";
    entity.transform = session.transform(box->group);
    entity.properties = {
        ir::Property{"x", geometry.x},
        ir::Property{"y", geometry.y},
        ir::Property{"w", geometry.w},
        ir::Property{"h", geometry.h},
        ir::Property{"label", text_content(session, box->label)},
    };
    if (rect.paint_attr.fill) entity.properties.push_back(ir::Property{"fill", *rect.paint_attr.fill});
    if (!group.identity_attr.class_.empty()) {
        entity.properties.push_back(ir::Property{"class", group.identity_attr.class_});
    }
    if (group.paint_attr.opacity) {
        entity.properties.push_back(ir::Property{"opacity", static_cast<double>(*group.paint_attr.opacity)});
    }
    return ProjectedEntity{std::move(entity), {box->rect, box->label}};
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

NodeRef target_of(const Set& set) {
    return std::visit([](const auto& attribute) { return attribute.node; }, set);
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

std::optional<Outcome> interpret_set(const Intent& intent, BackendSession& session) {
    if (!std::holds_alternative<Set>(intent)) return std::nullopt;
    const Set& set = std::get<Set>(intent);
    const std::optional<Id> group_id = marked_box(session, target_of(set));
    if (!group_id) return std::nullopt;
    const std::optional<Node> group_payload = session.node(*group_id);
    if (!group_payload || !std::holds_alternative<SVGNode>(*group_payload)) return std::nullopt;
    const std::string& box_id = std::get<SVGNode>(*group_payload).identity_attr.id;
    const std::optional<Id> rect_id = session.find(box_id + "-rect");
    const std::optional<Id> label_id = session.find(box_id + "-label");

    const NodeRef group = SvgIdRef{box_id};
    const NodeRef rect = SvgIdRef{box_id + "-rect"};
    const NodeRef label = SvgIdRef{box_id + "-label"};
    const std::string attribute = attribute_name(set);
    std::vector<TreeChangeIntent> edits;
    if (attribute == "x" || attribute == "y" || attribute == "w" || attribute == "width" ||
        attribute == "h" || attribute == "height") {
        if (!rect_id) {
            return refused(Kind::Change,
                           fault::PluginError{"svg-editor.box",
                                              "box#" + box_id + " has no rectangle child"});
        }
        edits.push_back(retarget(set, rect));
    } else if (attribute == "text" || attribute == "content") {
        if (!label_id) {
            return refused(Kind::Change,
                           fault::PluginError{"svg-editor.box",
                                              "box#" + box_id + " has no label child"});
        }
        edits.push_back(retarget(set, label));
    } else if (attribute == "fill") {
        if (!rect_id) {
            return refused(Kind::Change,
                           fault::PluginError{"svg-editor.box",
                                              "box#" + box_id + " has no rectangle child"});
        }
        edits.push_back(retarget(set, group));
        edits.push_back(retarget(set, rect));
    } else if (attribute == "transform" || attribute == "opacity" || attribute == "class" ||
               attribute == "stroke" || attribute == "stroke-width") {
        edits.push_back(retarget(set, group));
    } else {
        return refused(Kind::Change,
                       fault::PluginError{std::string{plugin_id},
                                          "box#" + box_id + " has no attribute " + attribute});
    }
    return session.apply_backend(edits,
                                 "box#" + box_id + " updated: " +
                                     attribute_summary(set, attribute));
}

std::optional<Outcome> intercept(const Intent& intent, BackendSession& session) {
    if (std::optional<Outcome> set = interpret_set(intent, session)) return set;
    auto apply_box_operation = [&session](const auto& value,
                                          const std::string& summary) -> std::optional<Outcome> {
        const TreeChangeIntent operation{value};
        return session.apply_backend(std::span<const TreeChangeIntent>(&operation, 1), summary);
    };
    if (std::holds_alternative<Move>(intent)) {
        const Move& move = std::get<Move>(intent);
        if (const std::optional<Id> group = marked_box(session, move.node)) {
            const std::optional<BoxParts> box = parts(session, *group);
            if (box) {
                return apply_box_operation(
                    move, "box#" + box->id + " moved by (" + to_text(move.dx) + ", " +
                              to_text(move.dy) + ")");
            }
        }
    }
    if (std::holds_alternative<ScaleBy>(intent)) {
        const ScaleBy& scale = std::get<ScaleBy>(intent);
        if (const std::optional<Id> group = marked_box(session, scale.node)) {
            const std::optional<BoxParts> box = parts(session, *group);
            if (box) {
                return apply_box_operation(
                    scale, "box#" + box->id + " scaled by " + number_text(scale.factor));
            }
        }
    }
    if (std::holds_alternative<Delete>(intent)) {
        const Delete& remove = std::get<Delete>(intent);
        if (const std::optional<Id> group = marked_box(session, remove.node)) {
            const std::optional<BoxParts> box = parts(session, *group);
            if (box) return apply_box_operation(remove, "box#" + box->id + " deleted");
        }
    }
    if (std::holds_alternative<Front>(intent)) {
        const Front& front = std::get<Front>(intent);
        if (const std::optional<Id> group = marked_box(session, front.node)) {
            const std::optional<BoxParts> box = parts(session, *group);
            if (box) return apply_box_operation(front, "box#" + box->id + " moved to the front");
        }
    }
    if (std::holds_alternative<Back>(intent)) {
        const Back& back = std::get<Back>(intent);
        if (const std::optional<Id> group = marked_box(session, back.node)) {
            const std::optional<BoxParts> box = parts(session, *group);
            if (box) return apply_box_operation(back, "box#" + box->id + " moved to the back");
        }
    }
    if (std::holds_alternative<AddTo>(intent)) {
        const AddTo& add = std::get<AddTo>(intent);
        const std::optional<Id> moving = marked_box(session, add.node);
        const std::optional<Id> parent = marked_box(session, add.parent);
        if (moving) {
            const std::optional<BoxParts> box = parts(session, *moving);
            if (box) {
                return apply_box_operation(add, "box#" + box->id + " moved to the end of its parent");
            }
        }
        if (parent) {
            const std::optional<BoxParts> box = parts(session, *parent);
            if (box) return apply_box_operation(add, "node added to box#" + box->id);
        }
    }
    if (std::holds_alternative<Create>(intent)) {
        const Create& create = std::get<Create>(intent);
        const NodeRef parent = std::visit([](const auto& value) { return value.parent; }, create);
        if (const std::optional<Id> group = marked_box(session, parent)) {
            const std::optional<BoxParts> box = parts(session, *group);
            if (box) {
                const std::string child_id =
                    std::visit([](const auto& value) { return value.id; }, create);
                return apply_box_operation(create, child_id + " created in box#" + box->id);
            }
        }
    }
    if (std::holds_alternative<Ungroup>(intent)) {
        const NodeRef target = std::get<Ungroup>(intent).node;
        if (marked_box(session, target)) {
            return refused(Kind::Change,
                           fault::PluginError{std::string{plugin_id},
                                              "cannot ungroup interpreted box"});
        }
    }
    return std::nullopt;
}

Outcome create_box(const operation::CreateBox& intent, BackendSession& session) {
    std::vector<TreeChangeIntent> edits{
        Create{CreateGroup{intent.id, intent.parent, intent.parent_named}},
        SetModelKind{SvgIdRef{intent.id}, "box"},
        Create{CreateRect{intent.id + "-rect", intent.x, intent.y, intent.width, intent.height,
                          intent.fill, SvgIdRef{intent.id}, true}},
        Create{CreateText{intent.id + "-label", intent.x, intent.y, intent.label,
                          SvgIdRef{intent.id}, true}},
    };
    return session.apply_backend(edits, "box#" + intent.id + " created");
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
            {"h", ir::ValueKind::Length},
            {"label", ir::ValueKind::Text},
            {"fill", ir::ValueKind::Paint},
            {"class", ir::ValueKind::Text},
            {"opacity", ir::ValueKind::Number},
        },
    };
    if (!data.add(DataRegistration{std::string{plugin_id}, std::move(descriptor), &project_box})) {
        throw std::runtime_error("could not register the box type");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    if (!operations.add(
            OperationRegistration{std::string{plugin_id}, std::string{box_type}, &intercept})) {
        throw std::runtime_error("could not register box operations");
    }
    operations.set_create_box(&create_box);
}
