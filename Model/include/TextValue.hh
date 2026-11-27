#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "BasicType.hh"
#include "Color.hh"
#include "SVGNode.hh"

inline std::string display_quoted(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        if (character == '"' || character == '\\') escaped.push_back('\\');
        escaped.push_back(character);
    }
    return "\"" + escaped + "\"";
}

inline std::string display_quoted_if_needed(std::string_view text) {
    if (!text.empty() &&
        text.find_first_of(" \t\r\n\"\\") == std::string_view::npos) {
        return std::string{text};
    }
    return display_quoted(text);
}

struct DisplayValueText {
    std::string operator()(const std::string& value) const {
        return display_quoted_if_needed(value);
    }
    std::string operator()(bool value) const {
        return value ? "true" : "false";
    }
    std::string operator()(std::int64_t value) const {
        return std::to_string(value);
    }
    std::string operator()(double value) const { return number_text(value); }
    std::string operator()(const LengthPercentage& value) const {
        return to_text(value);
    }
    std::string operator()(const Paint& value) const { return to_text(value); }
    std::string operator()(const Transform& value) const {
        return transform_text(value);
    }
    std::string operator()(const std::vector<Shape::Point>& value) const {
        return points_text(value, false);
    }
    std::string operator()(const Container::ViewBox& value) const {
        return to_text(value);
    }
    std::string operator()(Text::Anchor value) const {
        return std::string{text_anchor_text(value)};
    }
};

template<typename Value>
std::string display_value_text(const Value& value) {
    return std::visit(DisplayValueText{}, value);
}
