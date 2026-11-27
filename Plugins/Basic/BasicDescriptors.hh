#pragma once

#include <array>
#include <functional>
#include <string_view>
#include <unordered_map>

#include "BasicData.hh"

namespace svg_editor::basic_plugin::detail {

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

inline const DescriptorMap& container_descriptors() {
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

inline const DescriptorMap& round_shape_descriptors() {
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

inline const DescriptorMap& line_polygon_descriptors() {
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

inline const DescriptorMap& text_descriptors() {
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

inline std::array<const DescriptorMap*, 4> descriptor_groups() {
    return {&container_descriptors(), &round_shape_descriptors(),
            &line_polygon_descriptors(), &text_descriptors()};
}

}  // namespace svg_editor::basic_plugin::detail
