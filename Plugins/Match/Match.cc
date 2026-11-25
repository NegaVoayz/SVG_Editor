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

constexpr std::string_view plugin_id = "svg-editor.match";
constexpr std::string_view match_type = "svg-editor.match";
constexpr std::string_view create_phrase = "create match";

struct MatchParts {
    Id group = no_id;
    Id head = no_id;
    Id body = no_id;
    std::string id;
};

struct MatchCreate {
    std::string id;
    LengthPercentage x;
    LengthPercentage y;
    operation::EntityRef parent;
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

std::optional<MatchParts> parts(BackendSession& session, Id group) {
    const std::optional<Node> payload = session.node(group);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    const SVGNode& element = std::get<SVGNode>(*payload);
    if (!std::holds_alternative<Container>(element.data)) return std::nullopt;
    const Container& container = std::get<Container>(element.data);
    if (!std::holds_alternative<Container::Group>(container.specific) ||
        std::get<Container::Group>(container.specific).data_kind != "match") {
        return std::nullopt;
    }

    const std::string& id = element.identity_attr.id;
    const std::optional<Id> head_candidate = session.find(id + "-head");
    const std::optional<Id> body_candidate = session.find(id + "-body");
    const std::optional<Id> head =
        head_candidate && session.parent(*head_candidate) == group ? head_candidate
                                                                   : std::nullopt;
    const std::optional<Id> body =
        body_candidate && session.parent(*body_candidate) == group ? body_candidate
                                                                   : std::nullopt;
    return MatchParts{group, head.value_or(no_id), body.value_or(no_id), id};
}

std::optional<ProjectedEntity> project_match(Id node, BackendSession& session) {
    const std::optional<MatchParts> match = parts(session, node);
    if (!match) return std::nullopt;
    const std::optional<Node> group_payload = session.node(match->group);
    if (!group_payload || !std::holds_alternative<SVGNode>(*group_payload)) {
        return std::nullopt;
    }
    const SVGNode& group = std::get<SVGNode>(*group_payload);

    ir::Entity entity;
    entity.id = match->id;
    entity.type = std::string{match_type};
    entity.display_name = "match";
    entity.transform = session.transform(match->group);

    std::vector<Id> hidden;
    if (match->head != no_id) hidden.push_back(match->head);
    if (match->body != no_id) hidden.push_back(match->body);

    const std::optional<Node> head_payload =
        match->head == no_id ? std::nullopt : session.node(match->head);
    if (head_payload && std::holds_alternative<SVGNode>(*head_payload)) {
        const SVGNode& head = std::get<SVGNode>(*head_payload);
        if (std::holds_alternative<Shape>(head.data) &&
            std::holds_alternative<Shape::Circle>(std::get<Shape>(head.data).specific)) {
            entity.properties.push_back(ir::Property{
                "head-radius",
                std::get<Shape::Circle>(std::get<Shape>(head.data).specific).r});
        }
    }

    const std::optional<Node> body_payload =
        match->body == no_id ? std::nullopt : session.node(match->body);
    if (body_payload && std::holds_alternative<SVGNode>(*body_payload)) {
        const SVGNode& body = std::get<SVGNode>(*body_payload);
        if (std::holds_alternative<Shape>(body.data) &&
            std::holds_alternative<Shape::Rect>(std::get<Shape>(body.data).specific)) {
            entity.properties.push_back(ir::Property{
                "body-length",
                std::get<Shape::Rect>(std::get<Shape>(body.data).specific).h});
        }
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

std::optional<MatchCreate> parse_match_args(std::span<const std::string> arguments,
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
    if (value_count != 3) {
        error = "create match takes '<id> <x> <y> [in <gid>]'";
        return std::nullopt;
    }

    const auto length = [&error](const std::string& word) -> std::optional<LengthPercentage> {
        const std::optional<LengthPercentage> parsed = operation::parse_length(word);
        if (!parsed) error = "cannot read '" + word + "' as a length";
        return parsed;
    };
    const std::optional<LengthPercentage> x = length(arguments[1]);
    const std::optional<LengthPercentage> y = length(arguments[2]);
    if (!x || !y) return std::nullopt;
    return MatchCreate{arguments[0], *x, *y, parent, parent_named};
}

std::expected<operation::ExtensionOperation, ir::Failure> parse_create_match(
    ParsedOperationView parsed) {
    std::string error;
    if (!parse_match_args(parsed.arguments, error)) {
        return std::unexpected(ir::Failure{std::string{plugin_id}, "parse", error});
    }
    return operation::ExtensionOperation{
        std::string{match_type}, std::string{create_phrase},
        std::vector<std::string>{parsed.arguments.begin(), parsed.arguments.end()}};
}

PluginResult create_match(const operation::ExtensionOperation& extension, BackendSession&) {
    std::string error;
    const std::optional<MatchCreate> match = parse_match_args(extension.arguments, error);
    if (!match) {
        return PluginResult::refused(ir::Failure{std::string{plugin_id}, "parse", error});
    }

    const NodeRef group = SvgIdRef{match->id};
    const NodeRef parent = match->parent.is_root() ? NodeRef{RootRef{}}
                                                   : NodeRef{SvgIdRef{match->parent.id}};
    std::vector<TreeChangeIntent> edits{
        Create{CreateGroup{match->id, parent, match->parent_named}},
        SetModelKind{SvgIdRef{match->id}, "match"},
        Set{SetTransform{group, translated(match->x, match->y)}},
        Create{CreateCircle{match->id + "-head", user_length(0.0F), user_length(0.0F),
                            user_length(1.0F),
                            Color{Color::Named{Color::NamedColorId::Red}}, group, true}},
        Create{CreateRect{match->id + "-body", user_length(-0.5F), user_length(-3.0F),
                          user_length(1.0F), user_length(3.0F),
                          Color{Color::Named{Color::NamedColorId::Yellow}}, group, true}},
    };
    return PluginResult::translated(std::move(edits), "match#" + match->id + " created");
}

PluginResult set_match_property(const operation::SetProperty& property,
                                BackendSession& session, Id anchor) {
    const std::optional<MatchParts> match = parts(session, anchor);
    if (!match) return PluginResult::pass();

    if (property.name == "head-radius" || property.name == "body-length") {
        const std::optional<LengthPercentage> length =
            operation::parse_length(property.value);
        if (!length) {
            return PluginResult::refused(ir::Failure{
                std::string{plugin_id}, "invalid-size",
                "cannot read '" + property.value + "' as " + property.name});
        }
        if (numeric_value(*length) <= 0.0F) {
            return PluginResult::refused(ir::Failure{
                std::string{plugin_id}, "invalid-size",
                property.name + " must be greater than zero"});
        }

        std::vector<TreeChangeIntent> edits;
        if (property.name == "head-radius") {
            if (match->head == no_id) {
                return PluginResult::refused(ir::Failure{
                    std::string{plugin_id}, "missing-head",
                    "match#" + match->id + " has no head child"});
            }
            edits.push_back(Set{SetR{SvgIdRef{match->id + "-head"}, *length}});
        } else {
            if (match->body == no_id) {
                return PluginResult::refused(ir::Failure{
                    std::string{plugin_id}, "missing-body",
                    "match#" + match->id + " has no body child"});
            }
            edits.push_back(Set{SetY{SvgIdRef{match->id + "-body"}, negated(*length)}});
            edits.push_back(Set{SetH{SvgIdRef{match->id + "-body"}, *length}});
        }
        return PluginResult::translated(
            std::move(edits), "match#" + match->id + " updated: " + property.name + "=" +
                                  property.value);
    }

    if (property.name == "class") {
        return PluginResult::translated(
            {Set{SetClass{SvgIdRef{match->id}, property.value}}},
            "match#" + match->id + " updated: class=\"" + property.value + "\"");
    }
    if (property.name == "opacity") {
        const std::optional<float> value = operation::parse_number(property.value);
        if (!value) {
            return PluginResult::refused(ir::Failure{
                std::string{plugin_id}, "invalid-opacity",
                "cannot read '" + property.value + "' as opacity"});
        }
        return PluginResult::translated(
            {Set{SetOpacity{SvgIdRef{match->id}, *value}}},
            "match#" + match->id + " updated: opacity=" + property.value);
    }

    return PluginResult::refused(ir::Failure{
        std::string{plugin_id}, "unsupported-property",
        "match#" + match->id + " has no attribute " + property.name});
}

PluginResult intercept(const Intent& intent, BackendSession& session, Id anchor) {
    const std::optional<MatchParts> match = parts(session, anchor);
    if (!match) return PluginResult::pass();

    if (std::holds_alternative<Set>(intent)) {
        return PluginResult::refused(ir::Failure{
            std::string{plugin_id}, "unsupported-property",
            "match#" + match->id + " does not support this core property"});
    }

    auto translated = [](TreeChangeIntent edit, std::string summary) {
        return PluginResult::translated({std::move(edit)}, std::move(summary));
    };
    if (std::holds_alternative<Move>(intent)) {
        const Move& move = std::get<Move>(intent);
        return translated(move, "match#" + match->id + " moved by (" +
                                    to_text(move.dx) + ", " + to_text(move.dy) + ")");
    }
    if (std::holds_alternative<ScaleBy>(intent)) {
        const ScaleBy& scale = std::get<ScaleBy>(intent);
        return translated(scale, "match#" + match->id + " scaled by " +
                                     number_text(scale.factor));
    }
    if (std::holds_alternative<Delete>(intent)) {
        return translated(std::get<Delete>(intent), "match#" + match->id + " deleted");
    }
    if (std::holds_alternative<Front>(intent)) {
        return translated(std::get<Front>(intent),
                          "match#" + match->id + " moved to the front");
    }
    if (std::holds_alternative<Back>(intent)) {
        return translated(std::get<Back>(intent),
                          "match#" + match->id + " moved to the back");
    }
    if (std::holds_alternative<AddTo>(intent)) {
        const AddTo& add = std::get<AddTo>(intent);
        const bool moving_match = std::holds_alternative<SvgIdRef>(add.node) &&
                                  std::get<SvgIdRef>(add.node).name == match->id;
        if (moving_match) {
            return translated(add, "match#" + match->id + " moved to the end of its parent");
        }
        std::string child = "node";
        if (std::holds_alternative<SvgIdRef>(add.node)) {
            child = std::get<SvgIdRef>(add.node).name;
        }
        return translated(add, child + " added to match#" + match->id);
    }
    if (std::holds_alternative<Create>(intent)) {
        const Create& create = std::get<Create>(intent);
        const std::string child =
            std::visit([](const auto& value) { return value.id; }, create);
        return translated(create, child + " created in match#" + match->id);
    }
    if (std::holds_alternative<Group>(intent)) {
        const Group& group = std::get<Group>(intent);
        return translated(group, "match#" + match->id + " added to group " + group.id);
    }
    if (std::holds_alternative<Ungroup>(intent)) {
        return PluginResult::refused(ir::Failure{
            std::string{plugin_id}, "unsupported-operation",
            "cannot ungroup interpreted match"});
    }
    return PluginResult::pass();
}

}  // namespace

SVG_EDITOR_PLUGIN_EXPORT std::uint32_t svg_editor_plugin_abi_version() {
    return svg_editor::plugin::abi_version;
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_data(
    svg_editor::interpreter::DataPluginSet& data) {
    ir::TypeDescriptor descriptor{
        std::string{match_type},
        "match",
        {
            {"head-radius", ir::ValueKind::Length},
            {"body-length", ir::ValueKind::Length},
            {"class", ir::ValueKind::Text},
            {"opacity", ir::ValueKind::Number},
        },
    };
    if (!data.add(DataRegistration{std::string{plugin_id}, std::move(descriptor),
                                   &project_match})) {
        throw std::runtime_error("could not register the match type");
    }
}

SVG_EDITOR_PLUGIN_EXPORT void svg_editor_register_operations(
    svg_editor::interpreter::OperationPluginSet& operations) {
    OperationRegistration registration{
        std::string{plugin_id},
        std::string{match_type},
        ExtensionDeclaration{std::string{create_phrase},
                             "create a red-headed match with a yellow body",
                             &parse_create_match, &create_match},
        &intercept,
        &set_match_property,
    };
    if (!operations.add(std::move(registration))) {
        throw std::runtime_error("could not register match operations");
    }
}
