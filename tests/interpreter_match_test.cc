#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Interpreter.hh"
#include "Planner.hh"
#include "PluginRuntime.hh"

#ifndef SVG_EDITOR_MATCH_PLUGIN_DIR
#error "SVG_EDITOR_MATCH_PLUGIN_DIR is required"
#endif

#ifndef SVG_EDITOR_MATCH_TEST_FILE
#error "SVG_EDITOR_MATCH_TEST_FILE is required"
#endif

namespace {

using namespace svg_editor;
using interpreter::Interpreter;
using interpreter::Result;

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

template<typename Operation>
Result dispatch(Interpreter& interpreter, Operation operation) {
    return interpreter.dispatch(ir::Operation{std::move(operation)});
}

Result create_match(plugin::PluginRuntime& plugins,
                    std::vector<std::string> words) {
    const interpreter::CommandResult result =
        plugins.invoke(interpreter::ParsedCommandView{words});
    if (std::holds_alternative<interpreter::CommandOutput>(result)) {
        return Result{ir::ResultKind::Change,
                      ir::Failure{"test", "output", "unexpected output"}};
    }
    return std::get<Result>(result);
}

const ir::Entity* row(const ir::TreeView& tree, std::string_view id) {
    for (const ir::TreeRow& item : tree.rows) {
        if (item.entity.id == id) return &item.entity;
    }
    return nullptr;
}

const ir::Property* property(const ir::Entity& entity, std::string_view name) {
    for (const ir::Property& item : entity.properties) {
        if (item.name == name) return &item;
    }
    return nullptr;
}

std::optional<SVGNode> raw_node(Document& document, std::string_view id) {
    const std::optional<Id> node = document.find(id);
    if (!node) return std::nullopt;
    const std::optional<Node> payload = document.node(*node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    return std::get<SVGNode>(*payload);
}

std::optional<Shape::Circle> raw_circle(Document& document, std::string_view id) {
    const std::optional<SVGNode> node = raw_node(document, id);
    if (!node || !std::holds_alternative<Shape>(node->data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(node->data);
    if (!std::holds_alternative<Shape::Circle>(shape.specific)) return std::nullopt;
    return std::get<Shape::Circle>(shape.specific);
}

std::optional<Shape::Rect> raw_rect(Document& document, std::string_view id) {
    const std::optional<SVGNode> node = raw_node(document, id);
    if (!node || !std::holds_alternative<Shape>(node->data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(node->data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) return std::nullopt;
    return std::get<Shape::Rect>(shape.specific);
}

float length_value(const LengthPercentage& value) {
    return std::get<Length>(value).value;
}

bool is_named(const std::optional<Paint>& paint, Color::NamedColorId id) {
    if (!paint || !std::holds_alternative<Color>(*paint)) return false;
    const Color& color = std::get<Color>(*paint);
    const auto* named = std::get_if<Color::Named>(&color.specific);
    return named != nullptr && named->id == id;
}

std::string report_summary(const Result& result) {
    if (const auto* report = std::get_if<ir::Report>(&result.result)) return report->summary;
    return {};
}

bool has_code(const Result& result, std::string_view code) {
    const auto* failure = std::get_if<ir::Failure>(&result.result);
    return failure != nullptr && failure->code == code;
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{document, planner};
    plugin::PluginRuntime plugins{interpreter, std::span<const std::string_view>{}};
    plugins.load(SVG_EDITOR_MATCH_PLUGIN_DIR);
    CHECK(interpreter.has_type("svg-editor.match"));
    CHECK(plugins.has_command("create match"));

    CHECK(dispatch(interpreter, ir::Init{}).ok());
    const std::vector<std::string> create_words{"create", "match", "m", "10", "20"};
    const std::size_t before = document.position();
    CHECK(create_match(plugins, create_words).ok());
    CHECK(document.position() == before + 1);
    CHECK(document.element_count() == 3);
    CHECK(document.find("m").has_value());
    CHECK(document.find("m-head").has_value());
    CHECK(document.find("m-body").has_value());

    const std::optional<SVGNode> group = raw_node(document, "m");
    CHECK(group.has_value());
    if (group.has_value()) {
        CHECK(std::holds_alternative<Container>(group->data));
        if (std::holds_alternative<Container>(group->data)) {
            const Container& container = std::get<Container>(group->data);
            CHECK(std::holds_alternative<Container::Group>(container.specific));
            if (std::holds_alternative<Container::Group>(container.specific)) {
                CHECK(std::get<Container::Group>(container.specific).data_kind == "match");
            }
        }
    }

    const std::optional<Shape::Circle> head = raw_circle(document, "m-head");
    CHECK(head.has_value());
    if (head.has_value()) {
        CHECK(length_value(head->cx) == 0.0F);
        CHECK(length_value(head->cy) == 0.0F);
        CHECK(length_value(head->r) == 1.0F);
    }
    const std::optional<SVGNode> head_node = raw_node(document, "m-head");
    CHECK(head_node.has_value());
    if (head_node.has_value()) {
        CHECK(is_named(head_node->paint_attr.fill, Color::NamedColorId::Red));
    }

    const std::optional<Shape::Rect> body = raw_rect(document, "m-body");
    CHECK(body.has_value());
    if (body.has_value()) {
        CHECK(length_value(body->x) == -0.5F);
        CHECK(length_value(body->y) == -3.0F);
        CHECK(length_value(body->w) == 1.0F);
        CHECK(length_value(body->h) == 3.0F);
    }
    const std::optional<SVGNode> body_node = raw_node(document, "m-body");
    CHECK(body_node.has_value());
    if (body_node.has_value()) {
        CHECK(is_named(body_node->paint_attr.fill, Color::NamedColorId::Yellow));
    }

    const ir::TreeView tree = interpreter.tree();
    CHECK(tree.rows.size() == 4);
    const ir::Entity* match = row(tree, "m");
    CHECK(match != nullptr);
    if (match != nullptr) {
        CHECK(match->type == "svg:g");
        CHECK(match->display_name == "g");
    }
    CHECK(row(tree, "m-head") != nullptr);
    CHECK(row(tree, "m-body") != nullptr);

    const std::optional<ir::Entity> virtual_match =
        interpreter.entity("m");
    CHECK(virtual_match.has_value());
    if (virtual_match) {
        CHECK(virtual_match->type == "svg-editor.match");
        CHECK(virtual_match->display_name == "match");
        const ir::Property* head_radius =
            property(*virtual_match, "head-radius");
        const ir::Property* body_length =
            property(*virtual_match, "body-length");
        CHECK(head_radius != nullptr);
        CHECK(body_length != nullptr);
        if (head_radius != nullptr) {
            CHECK(length_value(std::get<LengthPercentage>(head_radius->value)) == 1.0F);
        }
        if (body_length != nullptr) {
            CHECK(length_value(std::get<LengthPercentage>(body_length->value)) == 3.0F);
        }
    }

    const Result hidden = dispatch(interpreter, ir::Show{"m-head"});
    CHECK(!hidden.ok());
    CHECK(has_code(hidden, "missing-entity"));

    const Result radius =
        dispatch(interpreter, ir::SetProperty{
                                  ir::EntityRef::named("m"), "head-radius", "2"});
    CHECK(radius.ok());
    CHECK(report_summary(radius) == "match#m updated: head-radius=2");
    const std::optional<Shape::Circle> resized_head = raw_circle(document, "m-head");
    CHECK(resized_head.has_value());
    if (resized_head.has_value()) CHECK(length_value(resized_head->r) == 2.0F);

    const Result length =
        dispatch(interpreter, ir::SetProperty{
                                  ir::EntityRef::named("m"), "body-length", "5"});
    CHECK(length.ok());
    CHECK(report_summary(length) == "match#m updated: body-length=5");
    const std::optional<Shape::Rect> resized_body = raw_rect(document, "m-body");
    CHECK(resized_body.has_value());
    if (resized_body.has_value()) {
        CHECK(length_value(resized_body->y) == -5.0F);
        CHECK(length_value(resized_body->h) == 5.0F);
    }

    CHECK(dispatch(interpreter,
                   ir::SetProperty{ir::EntityRef::named("m"), "class",
                                          "enemy active"})
              .ok());
    CHECK(dispatch(interpreter,
                   ir::SetProperty{ir::EntityRef::named("m"), "opacity",
                                          "0.5"})
              .ok());
    const std::optional<SVGNode> styled_group = raw_node(document, "m");
    CHECK(styled_group.has_value());
    if (styled_group.has_value()) {
        CHECK(styled_group->identity_attr.class_ == "enemy active");
        CHECK(styled_group->paint_attr.opacity.has_value());
        if (styled_group->paint_attr.opacity) {
            CHECK(*styled_group->paint_attr.opacity == 0.5F);
        }
    }

    const Result zero = dispatch(interpreter, ir::SetProperty{
                                               ir::EntityRef::named("m"),
                                               "head-radius", "0"});
    CHECK(!zero.ok());
    CHECK(has_code(zero, "invalid-size"));
    const Result bad_value = dispatch(interpreter, ir::SetProperty{
                                                     ir::EntityRef::named("m"),
                                                     "body-length", "wide"});
    CHECK(!bad_value.ok());
    CHECK(has_code(bad_value, "invalid-size"));
    const Result unsupported =
        dispatch(interpreter, ir::SetProperty{
                                  ir::EntityRef::named("m"), "colour", "red"});
    CHECK(!unsupported.ok());
    CHECK(has_code(unsupported, "unsupported-property"));

    const Result moved = dispatch(
        interpreter,
        ir::Move{ir::EntityRef::named("m"),
                        Length{3.0F, Length::Unit::UserUnit},
                        Length{4.0F, Length::Unit::UserUnit}});
    CHECK(moved.ok());
    CHECK(report_summary(moved).find("match#m moved by") != std::string::npos);
    const Result scaled =
        dispatch(interpreter, ir::ScaleBy{ir::EntityRef::named("m"), 2.0F});
    CHECK(scaled.ok());
    CHECK(report_summary(scaled).find("match#m scaled by 2") != std::string::npos);

    CHECK(dispatch(interpreter,
                   ir::CreateNode{"extra", "svg:rect",
                                  ir::EntityRef::named("m"), true})
              .ok());
    CHECK(row(interpreter.tree(), "extra") != nullptr);
    CHECK(row(interpreter.tree(), "m-head") != nullptr);

    CHECK(dispatch(interpreter, ir::Undo{}).ok());
    CHECK(row(interpreter.tree(), "extra") == nullptr);
    CHECK(dispatch(interpreter, ir::Redo{}).ok());
    CHECK(row(interpreter.tree(), "extra") != nullptr);

    CHECK(dispatch(interpreter, ir::CreateNode{"c-head", "svg:rect"})
              .ok());
    const std::vector<std::string> collision_words{"create", "match", "c", "1", "2", "in", "m"};
    const Result refused = create_match(plugins, collision_words);
    CHECK(!refused.ok());
    CHECK(!document.find("c").has_value());
    CHECK(document.find("c-head").has_value());

    CHECK(dispatch(interpreter, ir::Save{std::string{SVG_EDITOR_MATCH_TEST_FILE}}).ok());
    CHECK(std::filesystem::exists(SVG_EDITOR_MATCH_TEST_FILE));
    CHECK(dispatch(interpreter, ir::Read{std::string{SVG_EDITOR_MATCH_TEST_FILE}}).ok());
    const ir::TreeView loaded = interpreter.tree();
    CHECK(row(loaded, "m") != nullptr);
    CHECK(row(loaded, "m-head") != nullptr);
    CHECK(row(loaded, "m-body") != nullptr);
    CHECK(row(loaded, "extra") != nullptr);

    Interpreter restarted{document, planner};
    plugin::PluginRuntime restarted_plugins{
        restarted, std::span<const std::string_view>{}};
    restarted_plugins.load(SVG_EDITOR_MATCH_PLUGIN_DIR);
    const ir::Entity* restarted_match = row(restarted.tree(), "m");
    CHECK(restarted_match != nullptr);
    if (restarted_match != nullptr) CHECK(restarted_match->type == "svg:g");
    const std::optional<ir::Entity> restarted_virtual =
        restarted.entity("m");
    CHECK(restarted_virtual.has_value());
    if (restarted_virtual) {
        CHECK(restarted_virtual->type == "svg-editor.match");
    }

    return failures == 0 ? 0 : 1;
}
