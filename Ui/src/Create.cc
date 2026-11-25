// The `create` verb, and the element kinds it can build: one builder per kind, a table of
// them, and the one reader that looks a kind up in that table.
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
#include "Exhaustive.hh"
#include "Operation.hh"
#include "Quoting.hh"
#include "SvgValue.hh"

namespace {

namespace op = svg_editor::operation;

// One kind: the word that names it, and what it makes of the id, the values and the place
// the line named. The values are what follows the kind with `in <gid>` already off the end,
// so a builder reads exactly what its own kind asks for. What comes back is a Create, which
// is the one instruction the rest of the pipeline sees.
struct ElementKind {
    std::string_view name;
    op::Operation (*build)(const std::string& id, const Words& values, const NodeRef& parent);
};

op::Operation build_group(const std::string& id, const Words& values, const NodeRef& parent) {
    expect(values.size(), 0, "create g takes '<id> [in <gid>]'");
    return op::Operation{Intent{Create{CreateGroup{id, parent}}}};
}

op::Operation build_rect(const std::string& id, const Words& values, const NodeRef& parent) {
    expect_between(values.size(), 4, 5, "create rect takes '<id> <x> <y> <w> <h> [fill] [in <gid>]'");
    CreateRect intent{id, length_of(values[0]), length_of(values[1]), length_of(values[2]), length_of(values[3]),
                      std::nullopt};
    if (values.size() == 5) intent.fill = color_of(values[4]);
    intent.parent = parent;
    return op::Operation{Intent{Create{intent}}};
}

op::Operation build_circle(const std::string& id, const Words& values, const NodeRef& parent) {
    expect_between(values.size(), 3, 4, "create circle takes '<id> <cx> <cy> <r> [fill] [in <gid>]'");
    CreateCircle intent{id, length_of(values[0]), length_of(values[1]), length_of(values[2]), std::nullopt};
    if (values.size() == 4) intent.fill = color_of(values[3]);
    intent.parent = parent;
    return op::Operation{Intent{Create{intent}}};
}

op::Operation build_ellipse(const std::string& id, const Words& values, const NodeRef& parent) {
    expect_between(values.size(), 4, 5, "create ellipse takes '<id> <cx> <cy> <rx> <ry> [fill] [in <gid>]'");
    CreateEllipse intent{id,  length_of(values[0]), length_of(values[1]), length_of(values[2]),
                         length_of(values[3]), std::nullopt};
    if (values.size() == 5) intent.fill = color_of(values[4]);
    intent.parent = parent;
    return op::Operation{Intent{Create{intent}}};
}

// A line has no inside to fill, so the one colour it takes is its stroke.
op::Operation build_line(const std::string& id, const Words& values, const NodeRef& parent) {
    expect_between(values.size(), 4, 5, "create line takes '<id> <x1> <y1> <x2> <y2> [stroke] [in <gid>]'");
    CreateLine intent{id,  length_of(values[0]), length_of(values[1]), length_of(values[2]),
                      length_of(values[3]), std::nullopt};
    if (values.size() == 5) intent.stroke = color_of(values[4]);
    intent.parent = parent;
    return op::Operation{Intent{Create{intent}}};
}

op::Operation build_polygon(const std::string& id, const Words& values, const NodeRef& parent) {
    expect_least(values.size(), 1,
                 "create polygon takes '<id> \"<x,y ...>\" [fill] [in <gid>]', or "
                 "'<id> <x> <y> ... [fill] [in <gid>]'");

    std::string points;
    std::optional<Color> fill;

    // A quoted list is one word and may be followed by one fill word. Everything else is
    // read as bare coordinate words; an odd word count leaves the last word as the
    // optional fill after a complete sequence of coordinate pairs.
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

    CreatePolygon intent{id, points_of(points), std::move(fill)};
    if (intent.points.size() < 3) {
        throw ParseFailed{"a polygon needs at least three coordinate pairs"};
    }
    intent.parent = parent;
    return op::Operation{Intent{Create{intent}}};
}

op::Operation build_text(const std::string& id, const Words& values, const NodeRef& parent) {
    expect(values.size(), 3, "create text takes '<id> <x> <y> \"content\" [in <gid>]'");
    CreateText intent{id, length_of(values[0]), length_of(values[1]), values[2]};
    intent.parent = parent;
    return op::Operation{Intent{Create{intent}}};
}

op::Operation build_box(const std::string& id, const Words& values, const NodeRef& parent) {
    expect_between(values.size(), 5, 6,
                   "create box takes '<id> <x> <y> <w> <h> \"label\" [fill] [in <gid>]'");
    op::CreateBox intent{id, length_of(values[0]), length_of(values[1]), length_of(values[2]),
                         length_of(values[3]), values[4], std::nullopt};
    if (values.size() == 6) intent.fill = color_of(values[5]);
    intent.parent = parent;
    return op::CreateBox{intent.id, intent.x, intent.y, intent.width, intent.height,
                         intent.label, intent.fill, intent.parent, intent.parent_named};
}

// The kinds a `create` may name, in the order the help lists them. The array size is
// deduced from the rows, so adding an initializer cannot leave an empty lookup row.
constexpr auto kinds = std::to_array<ElementKind>({
    {"rect", build_rect},
    {"circle", build_circle},
    {"ellipse", build_ellipse},
    {"line", build_line},
    {"polygon", build_polygon},
    {"text", build_text},
    {"g", build_group},
    {"box", build_box},
});

// Adding a member to Create must add its front-end row. The row's contents still need a
// parse-and-dispatch test, but a kind cannot be added with no word for the user at all.
static_assert(std::size(kinds) == std::variant_size_v<Create> + 1,
              "the create table must cover every backend and plugin-owned create alternative");

constexpr auto kind_names = [] {
    std::array<std::string_view, kinds.size()> names;
    for (std::size_t index = 0; index < kinds.size(); ++index) names[index] = kinds[index].name;
    return names;
}();

}  // namespace

std::span<const std::string_view> element_kind_names() { return kind_names; }

// create <kind> <id> [values] [in <gid>]
Request parse_create(const Words& words) {
    expect_least(words.size(), 3,
                 "create takes an element kind and an id: 'create rect box 0 0 10 10', or 'create g layer'");
    const std::string& id = words[2];

    // Where the element goes comes off the end first, so the rest of the line is
    // exactly the values the kind asks for and nothing counts words twice.
    Words values{words.begin() + 3, words.end()};
    NodeRef parent = RootRef{};
    bool parent_named = false;
    if (values.size() >= 2 && values[values.size() - 2] == "in") {
        parent = reference_of(values.back());
        parent_named = true;
        values.resize(values.size() - 2);
    }

    for (const ElementKind& kind : kinds) {
        if (kind.name == words[1]) {
            op::Operation made = kind.build(id, values, parent);
            std::visit(
                [parent_named](auto& create) {
                    using T = std::remove_cvref_t<decltype(create)>;
                    if constexpr (std::is_same_v<T, Intent>) {
                        if (std::holds_alternative<Create>(create)) {
                            std::visit(
                                [parent_named](auto& element) {
                                    element.parent_named = parent_named;
                                },
                                std::get<Create>(create));
                        }
                    } else if constexpr (requires { create.parent_named = parent_named; }) {
                        create.parent_named = parent_named;
                    } else if constexpr (std::is_same_v<T, op::Extension>) {
                        // Extension targets are already parsed by their owning operation.
                    } else {
                        static_assert(always_false<T>, "a create intent has no parent_named field");
                    }
                },
                made);
            return std::visit(
                [](auto&& value) -> Request {
                    using T = std::remove_cvref_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, Intent> || std::is_same_v<T, op::CreateBox>) {
                        return std::forward<decltype(value)>(value);
                    } else {
                        return ParseError{"error: unhandled create operation"};
                    }
                },
                std::move(made));
        }
    }
    throw ParseFailed{"error: unknown shape type: " + quote_if_needed(words[1]) + " (is the plugin loaded?)"};
}

void register_create_command(CoreCommandRegistry& commands) {
    commands.add_command("create", parse_create);

    std::string kinds;
    for (const std::string_view kind : element_kind_names()) {
        if (!kinds.empty()) kinds += " | ";
        kinds += kind;
    }
    commands.add_help(CommandSection::Change, 10,
                      "  change   create <kind> <id> [values] [in <gid>]\n"
                      "             " +
                          kinds + "\n");
}
