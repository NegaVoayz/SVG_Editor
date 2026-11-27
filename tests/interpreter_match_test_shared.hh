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

#ifndef SVG_EDITOR_MATCH_PLUGIN_DIR
#error "SVG_EDITOR_MATCH_PLUGIN_DIR is required"
#endif

#ifndef SVG_EDITOR_MATCH_TEST_FILE
#error "SVG_EDITOR_MATCH_TEST_FILE is required"
#endif

namespace match_test {

using namespace svg_editor;
using interpreter::Interpreter;
using interpreter::Result;

inline int failures = 0;

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

template<typename Operation>
Result dispatch(Interpreter& interpreter, Operation operation) {
    return interpreter.dispatch(ir::Operation{std::move(operation)});
}

inline Result create_match(plugin::PluginRuntime& plugins,
                           std::vector<std::string> words) {
    const interpreter::CommandResult result =
        plugins.invoke(interpreter::ParsedCommandView{words});
    if (std::holds_alternative<interpreter::CommandOutput>(result)) {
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

inline const Shape* raw_shape(const SVGNode& node) {
    return std::get_if<Shape>(&node.data);
}

template<typename Specific>
inline std::optional<Specific> specific_of(const Shape& shape) {
    const Specific* specific = std::get_if<Specific>(&shape.specific);
    return specific == nullptr ? std::nullopt : std::optional<Specific>{*specific};
}

template<typename Specific>
inline std::optional<Specific> raw_specific(Document& document,
                                            std::string_view id) {
    const std::optional<SVGNode> node = raw_node(document, id);
    if (!node) return std::nullopt;
    const Shape* shape = raw_shape(*node);
    return shape == nullptr ? std::nullopt : specific_of<Specific>(*shape);
}

inline std::optional<Shape::Circle> raw_circle(Document& document,
                                               std::string_view id) {
    return raw_specific<Shape::Circle>(document, id);
}

inline std::optional<Shape::Rect> raw_rect(Document& document,
                                           std::string_view id) {
    return raw_specific<Shape::Rect>(document, id);
}

inline float length_value(const LengthPercentage& value) {
    return std::get<Length>(value).value;
}

inline const Color* color_of(const std::optional<Paint>& paint) {
    if (!paint) return nullptr;
    return std::get_if<Color>(&*paint);
}

inline bool is_named(const std::optional<Paint>& paint,
                     Color::NamedColorId id) {
    const Color* color = color_of(paint);
    if (color == nullptr) return false;
    const auto* named = std::get_if<Color::Named>(&color->specific);
    return named != nullptr && named->id == id;
}

inline std::string report_summary(const Result& result) {
    const auto* report = std::get_if<ir::Report>(&result.result);
    return report == nullptr ? std::string{} : report->summary;
}

inline bool has_code(const Result& result, std::string_view code) {
    const auto* failure = std::get_if<ir::Failure>(&result.result);
    return failure != nullptr && failure->code == code;
}

struct MatchFixture {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};
    Interpreter interpreter{planner};
    plugin::PluginRuntime plugins{
        interpreter, std::span<const std::string_view>{}};
};

void check_create(MatchFixture& fixture);
void check_properties(MatchFixture& fixture);
void check_structure_and_persistence(MatchFixture& fixture);

}  // namespace match_test

#define CHECK(condition) match_test::check((condition), #condition, __LINE__)
