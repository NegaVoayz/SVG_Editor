#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Document.hh"
#include "Intent.hh"
#include "Outcome.hh"

namespace svg_editor::editor_set {

std::optional<Refusal> finite_value(std::string_view attribute,
                                    LengthPercentage value);
std::optional<Refusal> nonnegative(std::string_view attribute,
                                   LengthPercentage value);
std::optional<Refusal> view_box_problem(const Container::ViewBox& box);
std::optional<Refusal> opacity_problem(float value);

std::string attribute_value_text(const LengthPercentage& value);
std::string attribute_value_text(float value);
std::string attribute_value_text(const std::string& value);
std::string attribute_value_text(const Paint& value);
std::string attribute_value_text(const std::vector<Shape::Point>& value);
std::string attribute_value_text(const Container::ViewBox& value);
std::string attribute_value_text(Text::Anchor value);
std::string attribute_value_text(const Transform& value);

template<typename T>
std::string attribute_value_text(const T&) = delete;

Outcome set_text(Transaction& document, Id node, const std::string& value,
                 std::string_view attribute);

}  // namespace svg_editor::editor_set
