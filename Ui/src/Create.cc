#include "Create.hh"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Command.hh"
#include "Operation.hh"
#include "Quoting.hh"
#include "SvgValue.hh"

namespace {

namespace op = svg_editor::operation;

struct ElementKind {
    std::string_view name;
    op::Operation (*build)(const std::string& id, const Words& values,
                           const op::EntityRef& parent);
};

op::Operation build_group(const std::string& id, const Words& values,
                          const op::EntityRef& parent) {
    expect(values.size(), 0, "create g takes '<id> [in <gid>]'");
    return op::Operation{op::Create{op::CreateGroup{id, parent}}};
}

op::Operation build_rect(const std::string& id, const Words& values,
                         const op::EntityRef& parent) {
    expect_between(values.size(), 4, 5,
                   "create rect takes '<id> <x> <y> <w> <h> [fill] [in <gid>]'");
    op::CreateRect create{id, length_of(values[0]), length_of(values[1]), length_of(values[2]),
                          length_of(values[3]), std::nullopt};
    if (values.size() == 5) create.fill = color_of(values[4]);
    create.parent = parent;
    return op::Operation{op::Create{create}};
}

op::Operation build_circle(const std::string& id, const Words& values,
                           const op::EntityRef& parent) {
    expect_between(values.size(), 3, 4,
                   "create circle takes '<id> <cx> <cy> <r> [fill] [in <gid>]'");
    op::CreateCircle create{id, length_of(values[0]), length_of(values[1]), length_of(values[2]),
                            std::nullopt};
    if (values.size() == 4) create.fill = color_of(values[3]);
    create.parent = parent;
    return op::Operation{op::Create{create}};
}

op::Operation build_ellipse(const std::string& id, const Words& values,
                            const op::EntityRef& parent) {
    expect_between(values.size(), 4, 5,
                   "create ellipse takes '<id> <cx> <cy> <rx> <ry> [fill] [in <gid>]'");
    op::CreateEllipse create{id, length_of(values[0]), length_of(values[1]),
                             length_of(values[2]), length_of(values[3]), std::nullopt};
    if (values.size() == 5) create.fill = color_of(values[4]);
    create.parent = parent;
    return op::Operation{op::Create{create}};
}

op::Operation build_line(const std::string& id, const Words& values,
                         const op::EntityRef& parent) {
    expect_between(values.size(), 4, 5,
                   "create line takes '<id> <x1> <y1> <x2> <y2> [stroke] [in <gid>]'");
    op::CreateLine create{id, length_of(values[0]), length_of(values[1]), length_of(values[2]),
                          length_of(values[3]), std::nullopt};
    if (values.size() == 5) create.stroke = color_of(values[4]);
    create.parent = parent;
    return op::Operation{op::Create{create}};
}

op::Operation build_polygon(const std::string& id, const Words& values,
                            const op::EntityRef& parent) {
    expect_least(values.size(), 1,
                 "create polygon takes '<id> \"<x,y ...>\" [fill] [in <gid>]', or "
                 "'<id> <x> <y> ... [fill] [in <gid>]'");

    std::string points;
    std::optional<Color> fill;
    const std::optional<std::vector<Shape::Point>> quoted = SvgValue::parse_points(values.front());
    if (quoted) {
        expect_between(values.size(), 1, 2,
                       "create polygon takes one quoted points list and an optional fill");
        points = values.front();
        if (values.size() == 2) fill = color_of(values[1]);
    } else {
        std::size_t coordinate_words = values.size();
        if (coordinate_words % 2 != 0) {
            const std::optional<Color> trailing = SvgValue::parse_color(values.back());
            if (trailing) {
                fill = trailing;
                --coordinate_words;
            }
        }
        for (std::size_t index = 0; index < coordinate_words; ++index) {
            if (!points.empty()) points.push_back(' ');
            points += values[index];
        }
    }

    op::CreatePolygon create{id, points_of(points), std::move(fill)};
    if (create.points.size() < 3) {
        throw ParseFailed{"a polygon needs at least three coordinate pairs"};
    }
    create.parent = parent;
    return op::Operation{op::Create{create}};
}

op::Operation build_text(const std::string& id, const Words& values,
                         const op::EntityRef& parent) {
    expect(values.size(), 3, "create text takes '<id> <x> <y> \"content\" [in <gid>]'");
    op::CreateText create{id, length_of(values[0]), length_of(values[1]), values[2]};
    create.parent = parent;
    return op::Operation{op::Create{create}};
}

constexpr auto kinds = std::to_array<ElementKind>({
    {"rect", build_rect},
    {"circle", build_circle},
    {"ellipse", build_ellipse},
    {"line", build_line},
    {"polygon", build_polygon},
    {"text", build_text},
    {"g", build_group},
});

constexpr auto kind_names = [] {
    std::array<std::string_view, kinds.size()> names;
    for (std::size_t index = 0; index < kinds.size(); ++index) names[index] = kinds[index].name;
    return names;
}();

}  // namespace

std::span<const std::string_view> element_kind_names() { return kind_names; }

Request parse_create(const Words& words) {
    expect_least(words.size(), 3,
                 "create takes an element kind and an id: 'create rect box 0 0 10 10', or "
                 "'create g layer'");
    const std::string& id = words[2];
    Words values{words.begin() + 3, words.end()};
    op::EntityRef parent = op::EntityRef::root();
    bool parent_named = false;
    if (values.size() >= 2 && values[values.size() - 2] == "in") {
        parent = reference_of(values.back());
        parent_named = true;
        values.resize(values.size() - 2);
    }

    for (const ElementKind& kind : kinds) {
        if (kind.name != words[1]) continue;
        op::Operation made = kind.build(id, values, parent);
        std::visit(
            [parent_named](auto& create) { create.parent_named = parent_named; },
            std::get<op::Create>(made));
        return made;
    }
    throw ParseFailed{"error: unknown shape type: " + quote_if_needed(words[1]) +
                      " (is the plugin loaded?)"};
}

void register_create_command(CoreCommandRegistry& commands) {
    commands.add_command("create", parse_create);
    std::string all_kinds;
    for (const std::string_view kind : element_kind_names()) {
        if (!all_kinds.empty()) all_kinds += " | ";
        all_kinds += kind;
    }
    commands.add_help(CommandSection::Change, 10,
                      "  change   create <kind> <id> [values] [in <gid>]\n"
                      "             " +
                          all_kinds + "\n");
}
