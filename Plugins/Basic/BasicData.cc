#include "BasicData.hh"

#include <array>
#include <functional>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace svg_editor::basic_plugin {

namespace {

constexpr std::string_view plugin_id = "svg-editor.basic";

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;
using DescriptorMap = StringMap<ir::TypeDescriptor>;
using FieldSet = std::unordered_set<std::string_view, StringHash, std::equal_to<>>;

const DescriptorMap& container_descriptors() {
    static const DescriptorMap values{
        {"svg:svg",
         {"svg:svg",
          "svg:svg",
          "svg",
          {{"width", ir::ValueKind::Length},
           {"height", ir::ValueKind::Length},
           {"viewBox", ir::ValueKind::ViewBox},
           {"xmlns", ir::ValueKind::Text},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:g",
         {"svg:g",
          "svg:g",
          "g",
          {{"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:defs",
         {"svg:defs",
          "svg:defs",
          "defs",
          {{"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:symbol",
         {"svg:symbol",
          "svg:symbol",
          "symbol",
          {{"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:switch",
         {"svg:switch",
          "svg:switch",
          "switch",
          {{"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
    };
    return values;
}

const DescriptorMap& round_shape_descriptors() {
    static const DescriptorMap values{
        {"svg:rect",
         {"svg:rect",
          "svg:rect",
          "rect",
          {{"x", ir::ValueKind::Length},
           {"y", ir::ValueKind::Length},
           {"w", ir::ValueKind::Length},
           {"h", ir::ValueKind::Length},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:circle",
         {"svg:circle",
          "svg:circle",
          "circle",
          {{"cx", ir::ValueKind::Length},
           {"cy", ir::ValueKind::Length},
           {"r", ir::ValueKind::Length},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:ellipse",
         {"svg:ellipse",
          "svg:ellipse",
          "ellipse",
          {{"cx", ir::ValueKind::Length},
           {"cy", ir::ValueKind::Length},
           {"rx", ir::ValueKind::Length},
           {"ry", ir::ValueKind::Length},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
    };
    return values;
}

const DescriptorMap& line_polygon_descriptors() {
    static const DescriptorMap values{
        {"svg:line",
         {"svg:line",
          "svg:line",
          "line",
          {{"x1", ir::ValueKind::Length},
           {"y1", ir::ValueKind::Length},
           {"x2", ir::ValueKind::Length},
           {"y2", ir::ValueKind::Length},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
        {"svg:polygon",
         {"svg:polygon",
          "svg:polygon",
          "polygon",
          {{"points", ir::ValueKind::Points},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform}}}},
    };
    return values;
}

const DescriptorMap& text_descriptors() {
    static const DescriptorMap values{
        {"svg:text",
         {"svg:text",
          "svg:text",
          "text",
          {{"x", ir::ValueKind::Length},
           {"y", ir::ValueKind::Length},
           {"dx", ir::ValueKind::Length},
           {"dy", ir::ValueKind::Length},
           {"text-anchor", ir::ValueKind::TextAnchor},
           {"font-size", ir::ValueKind::Length},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform},
           {"text", ir::ValueKind::Text}}}},
        {"svg:tspan",
         {"svg:tspan",
          "svg:tspan",
          "tspan",
          {{"x", ir::ValueKind::Length},
           {"y", ir::ValueKind::Length},
           {"dx", ir::ValueKind::Length},
           {"dy", ir::ValueKind::Length},
           {"text-anchor", ir::ValueKind::TextAnchor},
           {"font-size", ir::ValueKind::Length},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform},
           {"text", ir::ValueKind::Text}}}},
        {"svg:textPath",
         {"svg:textPath",
          "svg:textPath",
          "textPath",
          {{"startOffset", ir::ValueKind::Length},
           {"href", ir::ValueKind::Text},
           {"fill", ir::ValueKind::Paint},
           {"stroke", ir::ValueKind::Paint},
           {"stroke-width", ir::ValueKind::Length},
           {"class", ir::ValueKind::Text},
           {"opacity", ir::ValueKind::Number},
           {"transform", ir::ValueKind::Transform},
           {"text", ir::ValueKind::Text}}}},
    };
    return values;
}

std::array<const DescriptorMap*, 4> descriptor_groups() {
    return {&container_descriptors(), &round_shape_descriptors(),
            &line_polygon_descriptors(), &text_descriptors()};
}

const StringMap<FieldSet>& fields() {
    static const FieldSet shape_common{"fill", "stroke", "stroke-width", "class", "opacity",
                                       "transform"};
    const auto with = [](std::initializer_list<std::string_view> own) {
        FieldSet result = shape_common;
        result.insert(own);
        return result;
    };
    static const StringMap<FieldSet> values{
        {"svg:svg", {"width", "height", "viewBox", "xmlns", "fill", "stroke",
                     "stroke-width", "class", "opacity", "transform"}},
        {"svg:g", {"fill", "stroke", "stroke-width", "class", "opacity", "transform"}},
        {"svg:defs", shape_common},
        {"svg:symbol", shape_common},
        {"svg:switch", shape_common},
        {"svg:rect", with({"x", "y", "w", "width", "h", "height"})},
        {"svg:circle", with({"cx", "cy", "r"})},
        {"svg:ellipse", with({"cx", "cy", "rx", "ry"})},
        {"svg:line", with({"x1", "y1", "x2", "y2"})},
        {"svg:polygon", with({"points"})},
        {"svg:text",
         with({"x", "y", "dx", "dy", "text-anchor", "font-size", "text", "content",
               "label"})},
        {"svg:tspan",
         with({"x", "y", "dx", "dy", "text-anchor", "font-size", "text", "content",
               "label"})},
        {"svg:textPath", with({"startOffset", "href", "text", "content", "label"})},
    };
    return values;
}

std::optional<interpreter::ProjectedEntity> project_basic(
    ir::EntityRef, interpreter::ReadIntentFlow&) {
    // The interpreter's standard projection already has the descriptor shape for
    // ordinary SVG. Returning no replacement leaves that projection in effect and lets
    // a later virtual-type projector claim a marked group.
    return std::nullopt;
}

void register_group(interpreter::DataPluginSet& data,
                    const DescriptorMap& group) {
    for (const auto& [type, descriptor] : group) {
        if (!data.add(interpreter::DataRegistration{
                std::string{plugin_id}, descriptor, &project_basic})) {
            throw std::runtime_error("could not register SVG type " +
                                     std::string{type});
        }
    }
}

}  // namespace

const ir::TypeDescriptor* descriptor_of(std::string_view type) {
    for (const DescriptorMap* group : descriptor_groups()) {
        const auto found = group->find(type);
        if (found != group->end()) return &found->second;
    }
    return nullptr;
}

bool field_allowed(std::string_view type, std::string_view field) {
    const auto policy = fields().find(type);
    return policy != fields().end() && policy->second.contains(field);
}

void register_data(interpreter::DataPluginSet& data) {
    for (const DescriptorMap* group : descriptor_groups()) {
        register_group(data, *group);
    }
}

}  // namespace svg_editor::basic_plugin
