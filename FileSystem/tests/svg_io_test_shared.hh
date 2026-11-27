#pragma once

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Color.hh"
#include "Document.hh"
#include "ElementName.hh"
#include "FileSystem.hh"
#include "SvgFields.hh"
#include "SvgSchema.hh"
#include "TinyXml2Adapter.hh"

namespace svg_io_test {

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

inline std::filesystem::path file_named(std::string_view name) {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "svg_editor_svg_io";
    std::filesystem::create_directories(directory);
    return directory / std::string{name};
}

inline bool write_text(const std::filesystem::path& path,
                       std::string_view text) {
    std::ofstream file{path, std::ios::binary | std::ios::trunc};
    if (!file) return false;
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    return file.good();
}

inline std::string read_text(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

inline std::optional<Id> named(const Document& document,
                               std::string_view id) {
    return document.find(id);
}

inline std::optional<SVGNode> element_at(const Document& document, Id id) {
    const std::optional<Node> payload = document.node(id);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) {
        return std::nullopt;
    }
    return std::get<SVGNode>(*payload);
}

inline Outcome open(Document& document, std::string_view path) {
    FileSystem file_system{document};
    return file_system.translate(Read{std::string{path}});
}

inline Outcome save(Document& document, std::string_view path) {
    FileSystem file_system{document};
    return file_system.translate(Save{std::string{path}});
}

inline bool has_problem(const Outcome& outcome, SvgProblem problem) {
    if (outcome.ok()) return false;
    if (!std::holds_alternative<fault::InvalidSvg>(outcome.refusal())) {
        return false;
    }
    return std::get<fault::InvalidSvg>(outcome.refusal())
               .diagnostic.problem == problem;
}

inline std::optional<SvgDiagnostic> diagnostic_of(const Outcome& outcome) {
    if (outcome.ok()) return std::nullopt;
    const auto* invalid = std::get_if<fault::InvalidSvg>(&outcome.refusal());
    if (invalid == nullptr) return std::nullopt;
    return invalid->diagnostic;
}

inline bool near(float left, float right, float tolerance = 1.0e-4F) {
    return std::fabs(left - right) <= tolerance;
}

inline constexpr std::string_view full_svg =
    R"SVG(<?xml version="1.0" encoding="UTF-8"?>
<!-- declaration and comments are syntax, not tree nodes -->
<svg xmlns="http://www.w3.org/2000/svg" width="320mm" height="200mm" viewBox="0 0 320 200">
  <g id="layer" fill="RED" stroke="url(#paint) red" transform="translate(1 2) scale(2) rotate(30 10 20) skewX(15) skewY(-5)">
    <rect x="1" y="2" width="30" height="40" fill="#3366ff"/>
    <circle cx="50" cy="60" r="10" stroke="darkslategrey" stroke-width="2"/>
    <ellipse cx="70" cy="80" rx="12" ry="8"/>
    <line x1="0" y1="0" x2="20" y2="30" stroke="rgb(1, 2, 3)"/>
    <polygon points="0,0 10,0 5,10" opacity="0.5"/>
  </g>
  <defs><symbol id="mark"/></defs>
  <switch><g id="fallback"/></switch>
  <text x="20" y="40" text-anchor="middle" font-size="12pt">Hello &amp; &lt;SVG&gt;<tspan id="small" fill="rebeccapurple"> again</tspan><textPath id="along" xlink:href="#mark" startOffset="10%">path</textPath></text>
</svg>)SVG";

void check_schema_and_xml();
void check_full_document();
void check_roundtrip();
void check_validation();
void check_name_assignment();
void check_transform_serialization();

}  // namespace svg_io_test

#define CHECK(condition) svg_io_test::check((condition), #condition, __LINE__)
