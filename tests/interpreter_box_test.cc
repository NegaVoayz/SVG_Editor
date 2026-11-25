#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Interpreter.hh"
#include "Planner.hh"
#include "PluginRuntime.hh"

#ifndef SVG_EDITOR_BOX_PLUGIN_DIR
#error "SVG_EDITOR_BOX_PLUGIN_DIR is required"
#endif

#ifndef SVG_EDITOR_BOX_TEST_FILE
#error "SVG_EDITOR_BOX_TEST_FILE is required"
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
    return interpreter.dispatch(operation::Operation{std::move(operation)});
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

std::optional<Shape::Rect> raw_rect(Document& document, std::string_view id) {
    const std::optional<SVGNode> node = raw_node(document, id);
    if (!node || !std::holds_alternative<Shape>(node->data)) return std::nullopt;
    const Shape& shape = std::get<Shape>(node->data);
    if (!std::holds_alternative<Shape::Rect>(shape.specific)) return std::nullopt;
    return std::get<Shape::Rect>(shape.specific);
}

std::string raw_text(Document& document, std::string_view id) {
    const std::optional<Id> node = document.find(id);
    if (!node) return {};
    std::string text;
    for (const Id child : document.children(*node)) {
        const std::optional<Node> payload = document.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            text += std::get<PlainText>(*payload).content;
        }
    }
    return text;
}

float length_value(const LengthPercentage& value) {
    return std::get<Length>(value).value;
}

Length user_length(float value) {
    return Length{value, Length::Unit::UserUnit};
}

std::string report_summary(const Result& result) {
    if (const auto* report = std::get_if<ir::Report>(&result.result)) return report->summary;
    return {};
}

bool has_code(const Result& result, std::string_view code) {
    const auto* failure = std::get_if<ir::Failure>(&result.result);
    return failure != nullptr && failure->code == code;
}

bool is_rgb(const std::optional<Paint>& paint, std::uint8_t red, std::uint8_t green,
            std::uint8_t blue) {
    if (!paint || !std::holds_alternative<Color>(*paint)) return false;
    const Color& color = std::get<Color>(*paint);
    const auto* rgb = std::get_if<Color::RGB>(&color.specific);
    return rgb != nullptr && rgb->r == red && rgb->g == green && rgb->b == blue;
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
    plugins.load(SVG_EDITOR_BOX_PLUGIN_DIR);
    CHECK(interpreter.has_type("svg-editor.box"));
    CHECK(interpreter.has_operation_phrase("create box"));

    CHECK(dispatch(interpreter, operation::Init{}).ok());
    const std::vector<std::string> create_words{
        "create", "box", "status", "10", "20", "120", "40", "Ready", "#00ff00"};
    const auto parsed = interpreter.parse_operation(create_words);
    CHECK(parsed.has_value() && parsed->has_value());
    if (!parsed.has_value() || !parsed->has_value()) return 1;

    const std::size_t before = document.position();
    CHECK(interpreter.dispatch(**parsed).ok());
    CHECK(document.position() == before + 1);
    CHECK(document.element_count() == 3);
    CHECK(document.find("status").has_value());
    CHECK(document.find("status-rect").has_value());
    CHECK(document.find("status-label").has_value());
    const std::optional<SVGNode> backend_group = raw_node(document, "status");
    CHECK(backend_group.has_value());
    if (backend_group.has_value()) {
        CHECK(std::holds_alternative<Container>(backend_group->data));
        if (std::holds_alternative<Container>(backend_group->data)) {
            const Container& container = std::get<Container>(backend_group->data);
            CHECK(std::holds_alternative<Container::Group>(container.specific));
            if (std::holds_alternative<Container::Group>(container.specific)) {
                CHECK(std::get<Container::Group>(container.specific).data_kind == "box");
            }
        }
    }

    const ir::TreeView tree = interpreter.tree();
    CHECK(tree.rows.size() == 2);
    const ir::Entity* box = row(tree, "status");
    CHECK(box != nullptr);
    if (box != nullptr) {
        CHECK(box->type == "svg-editor.box");
        CHECK(box->display_name == "box");
        CHECK(property(*box, "x") != nullptr);
        CHECK(property(*box, "w") != nullptr);
        CHECK(property(*box, "label") != nullptr);
        CHECK(property(*box, "fill") != nullptr);
    }
    CHECK(row(tree, "status-rect") == nullptr);
    CHECK(row(tree, "status-label") == nullptr);

    const Result hidden = dispatch(interpreter, operation::Show{"status-rect"});
    CHECK(!hidden.ok());
    const auto* hidden_failure = std::get_if<ir::Failure>(&hidden.result);
    CHECK(hidden_failure != nullptr);
    if (hidden_failure != nullptr) CHECK(hidden_failure->code == "missing-entity");

    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetX{operation::EntityRef::named("status"), Length{
                                                                                   55.0F,
                                                                                   Length::Unit::UserUnit}}})
              .ok());
    const std::optional<Shape::Rect> moved_rect = raw_rect(document, "status-rect");
    CHECK(moved_rect.has_value());
    if (moved_rect.has_value()) CHECK(length_value(moved_rect->x) == 55.0F);

    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetContent{operation::EntityRef::named("status"),
                                                "Changed"}})
              .ok());
    const ir::TreeView changed = interpreter.tree();
    const ir::Entity* changed_box = row(changed, "status");
    CHECK(changed_box != nullptr);
    if (changed_box != nullptr) {
        const ir::Property* label = property(*changed_box, "label");
        CHECK(label != nullptr);
        if (label != nullptr) {
            CHECK(std::get<std::string>(label->value) == "Changed");
        }
    }
    CHECK(raw_text(document, "status-label") == "Changed");

    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetWidth{operation::EntityRef::named("status"),
                                              user_length(140.0F)}})
              .ok());
    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetHeight{operation::EntityRef::named("status"),
                                               user_length(70.0F)}})
              .ok());
    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetLabel{operation::EntityRef::named("status"),
                                              "Renamed"}})
              .ok());
    const std::optional<Shape::Rect> resized_rect = raw_rect(document, "status-rect");
    CHECK(resized_rect.has_value());
    if (resized_rect.has_value()) {
        CHECK(length_value(resized_rect->w) == 140.0F);
        CHECK(length_value(resized_rect->h) == 70.0F);
    }
    CHECK(raw_text(document, "status-label") == "Renamed");

    const Result moved = dispatch(
        interpreter, operation::Move{operation::EntityRef::named("status"), user_length(3.0F),
                                     user_length(4.0F)});
    CHECK(moved.ok());
    CHECK(report_summary(moved).find("box#status moved by") != std::string::npos);
    const Result scaled =
        dispatch(interpreter, operation::ScaleBy{operation::EntityRef::named("status"), 2.0F});
    CHECK(scaled.ok());
    CHECK(report_summary(scaled).find("box#status scaled by 2") != std::string::npos);

    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetFill{operation::EntityRef::named("status"),
                                             Color{Color::RGB{0, 0, 255}}}})
              .ok());
    const std::optional<SVGNode> filled_group = raw_node(document, "status");
    const std::optional<SVGNode> filled_rect_node = raw_node(document, "status-rect");
    CHECK(filled_group.has_value());
    CHECK(filled_rect_node.has_value());
    if (filled_group.has_value()) CHECK(is_rgb(filled_group->paint_attr.fill, 0, 0, 255));
    if (filled_rect_node.has_value()) {
        CHECK(is_rgb(filled_rect_node->paint_attr.fill, 0, 0, 255));
    }
    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetClass{operation::EntityRef::named("status"),
                                              "boxed"}})
              .ok());
    CHECK(dispatch(interpreter, operation::SetProperty{
                          operation::SetOpacity{operation::EntityRef::named("status"), 0.75F}})
              .ok());
    CHECK(dispatch(interpreter,
                   operation::SetProperty{operation::SetTransform{
                       operation::EntityRef::named("status"),
                       matrix_transform(1.0, 0.0, 0.0, 1.0, 9.0, 11.0)}})
              .ok());
    const std::optional<SVGNode> styled_group = raw_node(document, "status");
    CHECK(styled_group.has_value());
    if (styled_group.has_value()) {
        CHECK(styled_group->identity_attr.class_ == "boxed");
        CHECK(styled_group->paint_attr.opacity.has_value());
        if (styled_group->paint_attr.opacity) {
            CHECK(*styled_group->paint_attr.opacity == 0.75F);
        }
        CHECK(length_value(styled_group->transform_attr.transform.e) == 9.0F);
        CHECK(length_value(styled_group->transform_attr.transform.f) == 11.0F);
    }

    const Result unsupported = dispatch(
        interpreter,
        operation::SetProperty{operation::SetCx{operation::EntityRef::named("status"),
                                                Length{1.0F, Length::Unit::UserUnit}}});
    CHECK(!unsupported.ok());
    if (const auto* failure = std::get_if<ir::Failure>(&unsupported.result)) {
        CHECK(failure->plugin == "svg-editor.box");
        CHECK(failure->code == "unsupported-property");
    }

    const Result ungroup =
        dispatch(interpreter, operation::Ungroup{operation::EntityRef::named("status")});
    CHECK(!ungroup.ok());
    if (const auto* failure = std::get_if<ir::Failure>(&ungroup.result)) {
        CHECK(failure->code == "unsupported-operation");
    }

    CHECK(dispatch(interpreter, operation::Create{
                          operation::CreateRect{
                              "note", Length{2.0F, Length::Unit::UserUnit},
                              Length{3.0F, Length::Unit::UserUnit},
                              Length{4.0F, Length::Unit::UserUnit},
                              Length{5.0F, Length::Unit::UserUnit}, std::nullopt,
                              operation::EntityRef::named("status"), true}})
              .ok());
    const ir::TreeView with_child = interpreter.tree();
    CHECK(with_child.rows.size() == 3);
    CHECK(row(with_child, "note") != nullptr);
    CHECK(row(with_child, "status-rect") == nullptr);

    CHECK(dispatch(interpreter, operation::Undo{}).ok());
    CHECK(interpreter.tree().rows.size() == 2);
    CHECK(dispatch(interpreter, operation::Redo{}).ok());
    CHECK(interpreter.tree().rows.size() == 3);

    CHECK(dispatch(interpreter, operation::Create{
                          operation::CreateRect{
                              "detached", user_length(1.0F), user_length(2.0F),
                              user_length(3.0F), user_length(4.0F), std::nullopt,
                              operation::EntityRef::root(), false}})
              .ok());
    const std::optional<Id> detached = document.find("detached");
    CHECK(detached.has_value());
    const Result attached =
        dispatch(interpreter, operation::AddTo{operation::EntityRef::named("status"),
                                               operation::EntityRef::named("detached")});
    CHECK(attached.ok());
    CHECK(report_summary(attached).find("detached added to box#status") != std::string::npos);
    const std::optional<Id> status_anchor = document.find("status");
    CHECK(status_anchor.has_value());
    if (detached.has_value() && status_anchor.has_value()) {
        CHECK(document.parent(*detached) == status_anchor);
    }
    CHECK(row(interpreter.tree(), "detached") != nullptr);

    CHECK(dispatch(interpreter, operation::AddTo{operation::EntityRef::root(),
                                                 operation::EntityRef::named("detached")})
              .ok());
    if (detached.has_value()) CHECK(document.parent(*detached) == document.root());

    CHECK(dispatch(interpreter,
                   operation::Group{"pair",
                                    {operation::EntityRef::named("status"),
                                     operation::EntityRef::named("detached")}})
              .ok());
    CHECK(row(interpreter.tree(), "pair") != nullptr);
    if (detached.has_value()) {
        const std::optional<Id> pair = document.find("pair");
        CHECK(pair.has_value());
        if (pair.has_value()) CHECK(document.parent(*detached) == pair);
    }
    CHECK(dispatch(interpreter, operation::Ungroup{operation::EntityRef::named("status")})
              .ok() == false);
    const Result hidden_group =
        dispatch(interpreter, operation::Group{
                                  "leak", {operation::EntityRef::named("status-rect"),
                                           operation::EntityRef::named("detached")}});
    CHECK(!hidden_group.ok());
    CHECK(has_code(hidden_group, "missing-entity"));
    CHECK(dispatch(interpreter, operation::AddTo{operation::EntityRef::root(),
                                                 operation::EntityRef::named("status")})
              .ok());
    CHECK(dispatch(interpreter, operation::Delete{operation::EntityRef::named("pair")}).ok());
    CHECK(row(interpreter.tree(), "status") != nullptr);
    CHECK(row(interpreter.tree(), "detached") == nullptr);

    CHECK(dispatch(interpreter,
                   operation::ExtensionOperation{
                       "svg-editor.box",
                       "create box",
                       {"doomed", "0", "0", "1", "1", "Doomed"}})
              .ok());
    CHECK(dispatch(interpreter, operation::Delete{operation::EntityRef::named("doomed")})
              .ok());
    CHECK(!document.find("doomed").has_value());
    CHECK(!document.find("doomed-rect").has_value());
    CHECK(!document.find("doomed-label").has_value());

    CHECK(dispatch(interpreter, operation::Create{
                          operation::CreateGroup{"other"}})
              .ok());
    if (status_anchor.has_value()) CHECK(document.find("status") == status_anchor);
    CHECK(dispatch(interpreter, operation::Front{operation::EntityRef::named("status")}).ok());
    const std::vector<Id> front_order = document.children(document.root());
    CHECK(!front_order.empty());
    if (!front_order.empty() && status_anchor.has_value()) {
        CHECK(front_order.back() == *status_anchor);
    }
    CHECK(dispatch(interpreter, operation::Back{operation::EntityRef::named("status")}).ok());
    const std::vector<Id> back_order = document.children(document.root());
    CHECK(!back_order.empty());
    if (!back_order.empty() && status_anchor.has_value()) {
        CHECK(back_order.front() == *status_anchor);
    }
    CHECK(dispatch(interpreter, operation::Delete{operation::EntityRef::named("other")}).ok());

    CHECK(dispatch(interpreter, operation::Save{std::string{SVG_EDITOR_BOX_TEST_FILE}}).ok());
    CHECK(std::filesystem::exists(SVG_EDITOR_BOX_TEST_FILE));
    CHECK(dispatch(interpreter, operation::Read{std::string{SVG_EDITOR_BOX_TEST_FILE}}).ok());
    const ir::TreeView loaded = interpreter.tree();
    CHECK(row(loaded, "status") != nullptr);
    CHECK(row(loaded, "status-rect") == nullptr);
    CHECK(row(loaded, "status-label") == nullptr);
    CHECK(row(loaded, "note") != nullptr);
    CHECK(document.element_count() == 4);

    Interpreter restarted{document, planner};
    plugin::PluginRuntime restarted_plugins{
        restarted, std::span<const std::string_view>{}};
    restarted_plugins.load(SVG_EDITOR_BOX_PLUGIN_DIR);
    const ir::TreeView restarted_tree = restarted.tree();
    const ir::Entity* restarted_box = row(restarted_tree, "status");
    CHECK(restarted_box != nullptr);
    if (restarted_box != nullptr) CHECK(restarted_box->type == "svg-editor.box");
    CHECK(row(restarted_tree, "status-rect") == nullptr);
    CHECK(row(restarted_tree, "status-label") == nullptr);

    return failures == 0 ? 0 : 1;
}
