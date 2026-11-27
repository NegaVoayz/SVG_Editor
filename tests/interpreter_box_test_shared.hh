#pragma once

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

#ifndef SVG_EDITOR_BOX_PLUGIN_DIR
#error "SVG_EDITOR_BOX_PLUGIN_DIR is required"
#endif

#ifndef SVG_EDITOR_BOX_TEST_FILE
#error "SVG_EDITOR_BOX_TEST_FILE is required"
#endif

namespace box_test {

using namespace svg_editor;
using interpreter::Interpreter;
using interpreter::Result;

inline int failures = 0;

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

inline std::vector<Id> child_ids(const Document& document, Id parent) {
    std::vector<Id> result;
    for (const Id child : document.children(parent)) result.push_back(child);
    return result;
}

template<typename Operation>
Result dispatch(Interpreter& interpreter, Operation operation) {
    return interpreter.dispatch(ir::Operation{std::move(operation)});
}

inline Result create_box(plugin::PluginRuntime& plugins,
                         std::vector<std::string> words) {
    const interpreter::CommandResult result =
        plugins.invoke(interpreter::ParsedCommandView{words});
    if (const auto* output =
            std::get_if<interpreter::CommandOutput>(&result)) {
        static_cast<void>(output);
        return Result{ir::ResultKind::Change,
                      ir::Failure{"test", "output", "unexpected output"}};
    }
    return std::get<Result>(result);
}

inline const ir::Entity* row(const ir::TreeView& tree, std::string_view id) {
    for (const ir::TreeRow& item : tree.rows) {
        if (item.entity.id == id) return &item.entity;
    }
    return nullptr;
}

inline const ir::TreeRow* tree_row(const ir::TreeView& tree,
                                   std::string_view id) {
    for (const ir::TreeRow& item : tree.rows) {
        if (item.entity.id == id) return &item;
    }
    return nullptr;
}

inline const ir::Property* property(const ir::Entity& entity,
                                    std::string_view name) {
    for (const ir::Property& item : entity.properties) {
        if (item.name == name) return &item;
    }
    return nullptr;
}

inline std::optional<SVGNode> svg_node(const Node& payload) {
    if (!std::holds_alternative<SVGNode>(payload)) return std::nullopt;
    return std::get<SVGNode>(payload);
}

inline std::optional<SVGNode> raw_node(Document& document,
                                       std::string_view id) {
    const std::optional<Id> handle = document.find(id);
    if (!handle) return std::nullopt;
    const std::optional<Node> payload = document.node(*handle);
    if (!payload) return std::nullopt;
    return svg_node(*payload);
}

inline std::optional<Shape::Rect> raw_rect(Document& document,
                                           std::string_view id) {
    const std::optional<SVGNode> node = raw_node(document, id);
    if (!node) return std::nullopt;
    const auto* shape = std::get_if<Shape>(&node->data);
    if (shape == nullptr) return std::nullopt;
    const auto* rect = std::get_if<Shape::Rect>(&shape->specific);
    if (rect == nullptr) return std::nullopt;
    return *rect;
}

inline std::string raw_text(Document& document, std::string_view id) {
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

inline float length_value(const LengthPercentage& value) {
    return std::get<Length>(value).value;
}

inline Length user_length(float value) {
    return Length{value, Length::Unit::UserUnit};
}

inline std::string report_summary(const Result& result) {
    const auto* report = std::get_if<ir::Report>(&result.result);
    return report == nullptr ? std::string{} : report->summary;
}

inline bool has_code(const Result& result, std::string_view code) {
    const auto* failure = std::get_if<ir::Failure>(&result.result);
    return failure != nullptr && failure->code == code;
}

inline const Color* color_of(const std::optional<Paint>& paint) {
    if (!paint) return nullptr;
    return std::get_if<Color>(&*paint);
}

inline const Color::RGB* rgb_of(const Color& color) {
    return std::get_if<Color::RGB>(&color.specific);
}

inline bool is_rgb(const std::optional<Paint>& paint, std::uint8_t red,
                   std::uint8_t green, std::uint8_t blue) {
    const Color* color = color_of(paint);
    if (color == nullptr) return false;
    const Color::RGB* rgb = rgb_of(*color);
    if (rgb == nullptr) return false;
    return rgb->r == red && rgb->g == green && rgb->b == blue;
}

struct BoxFixture {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    plugin::PluginRuntime plugins{
        interpreter, std::span<const std::string_view>{}};
};

void check_create(BoxFixture& fixture);
void check_properties(BoxFixture& fixture);
void check_structure(BoxFixture& fixture);
void check_persistence(BoxFixture& fixture);

}  // namespace box_test

#define CHECK(condition) box_test::check((condition), #condition, __LINE__)
