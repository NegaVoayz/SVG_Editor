#include "Rendering.hh"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include "Quoting.hh"
#include "Brief.hh"
#include "SVGNode.hh"

namespace {

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

enum class DisplayClass {
    Other,
    Geometric,
    Class,
    TextStyle,
};

enum class PropertyDisplay {
    Default,
    QuotedText,
    Points,
    ViewBox,
};

const StringMap<PropertyDisplay>& property_displays() {
    static const StringMap<PropertyDisplay> values{
        {"xmlns", PropertyDisplay::QuotedText},
        {"points", PropertyDisplay::Points},
        {"viewBox", PropertyDisplay::ViewBox},
    };
    return values;
}

const StringMap<DisplayClass>& display_classes() {
    static const StringMap<DisplayClass> values{
        {"", DisplayClass::Geometric},
        {"x", DisplayClass::Geometric},
        {"y", DisplayClass::Geometric},
        {"w", DisplayClass::Geometric},
        {"h", DisplayClass::Geometric},
        {"cx", DisplayClass::Geometric},
        {"cy", DisplayClass::Geometric},
        {"r", DisplayClass::Geometric},
        {"rx", DisplayClass::Geometric},
        {"ry", DisplayClass::Geometric},
        {"x1", DisplayClass::Geometric},
        {"y1", DisplayClass::Geometric},
        {"x2", DisplayClass::Geometric},
        {"y2", DisplayClass::Geometric},
        {"dx", DisplayClass::Geometric},
        {"dy", DisplayClass::Geometric},
        {"class", DisplayClass::Class},
        {"text-anchor", DisplayClass::TextStyle},
        {"font-size", DisplayClass::TextStyle},
    };
    return values;
}

const std::unordered_set<std::string_view, StringHash, std::equal_to<>>&
dimension_names() {
    static const std::unordered_set<std::string_view, StringHash, std::equal_to<>>
        values{"width", "height"};
    return values;
}

const std::unordered_set<std::string_view, StringHash, std::equal_to<>>&
text_coordinate_names() {
    static const std::unordered_set<std::string_view, StringHash, std::equal_to<>>
        values{"x", "y"};
    return values;
}

DisplayClass display_class_of(std::string_view name) {
    const auto found = display_classes().find(name);
    return found == display_classes().end() ? DisplayClass::Other : found->second;
}

std::string ir_value_text(const svg_editor::ir::Value& value) {
    return std::visit(
        [](const auto& item) -> std::string {
            using T = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::string>) return quote_if_needed(item);
            else if constexpr (std::is_same_v<T, bool>) return item ? "true" : "false";
            else if constexpr (std::is_same_v<T, std::int64_t>) return std::to_string(item);
            else if constexpr (std::is_same_v<T, double>) {
                return number_text(static_cast<float>(item));
            } else if constexpr (std::is_same_v<T, LengthPercentage>) return to_text(item);
            else if constexpr (std::is_same_v<T, Paint>) return to_text(item);
            else if constexpr (std::is_same_v<T, std::vector<Shape::Point>>) {
                return points_text(item, false);
            } else if constexpr (std::is_same_v<T, Container::ViewBox>) {
                return to_text(item);
            } else if constexpr (std::is_same_v<T, Text::Anchor>) {
                return std::string{text_anchor_text(item)};
            }
            else return transform_text(item);
        },
        value);
}

std::string property_text(const svg_editor::ir::Property& property) {
    if (property.name.empty() && std::holds_alternative<std::string>(property.value)) {
        return std::get<std::string>(property.value);
    }
    const auto display = property_displays().find(property.name);
    if (display != property_displays().end()) {
        switch (display->second) {
            case PropertyDisplay::QuotedText:
                if (std::holds_alternative<std::string>(property.value)) {
                    return property.name + "=" +
                           quoted(std::get<std::string>(property.value));
                }
                break;
            case PropertyDisplay::Points:
                if (std::holds_alternative<std::vector<Shape::Point>>(
                        property.value)) {
                    return "points=" +
                           quoted(points_text(
                               std::get<std::vector<Shape::Point>>(property.value),
                               false));
                }
                break;
            case PropertyDisplay::ViewBox:
                if (std::holds_alternative<Container::ViewBox>(property.value)) {
                    return "viewBox=" +
                           quoted(to_text(
                               std::get<Container::ViewBox>(property.value)));
                }
                if (std::holds_alternative<std::string>(property.value)) {
                    return "viewBox=" +
                           quoted(std::get<std::string>(property.value));
                }
                break;
            case PropertyDisplay::Default:
                break;
        }
    }
    return (property.name.empty() ? std::string{} : property.name + "=") +
           ir_value_text(property.value);
}

std::vector<svg_editor::ir::Property> display_properties(
    const svg_editor::ir::Entity& entity) {
    StringMap<const svg_editor::ir::Property*> by_name;
    for (const svg_editor::ir::Property& property : entity.properties) {
        by_name.try_emplace(property.name, &property);
    }
    const auto find = [&](std::string_view name)
        -> const svg_editor::ir::Property* {
        const auto found = by_name.find(name);
        return found == by_name.end() ? nullptr : found->second;
    };
    const auto length = [](const svg_editor::ir::Property& property)
        -> const LengthPercentage& {
        return std::get<LengthPercentage>(property.value);
    };

    std::vector<svg_editor::ir::Property> properties;
    if (entity.type == "svg:svg") {
        if (by_name.contains("")) {
            return entity.properties;
        }
        const auto width = find("width");
        const auto height = find("height");
        std::string size;
        if (width == nullptr && height == nullptr) {
            size = "(unsized)";
        } else {
            const auto side = [](const LengthPercentage& value) {
                std::string text = to_text(value);
                if (std::holds_alternative<Length>(value) &&
                    std::get<Length>(value).unit == Length::Unit::UserUnit) {
                    text += " user units";
                }
                return text;
            };
            std::string text;
            if (width != nullptr && height != nullptr &&
                std::holds_alternative<Length>(length(*width)) &&
                std::holds_alternative<Length>(length(*height)) &&
                std::get<Length>(length(*width)).unit ==
                    std::get<Length>(length(*height)).unit) {
                const Length& w = std::get<Length>(length(*width));
                const Length& h = std::get<Length>(length(*height));
                const std::string suffix =
                    w.unit == Length::Unit::UserUnit
                        ? " user units"
                        : " " + std::string{unit_text(w.unit)};
                text = "(" + number_text(w.value) + " x " + number_text(h.value) +
                       suffix + ")";
            } else {
                text = "(" +
                       (width == nullptr ? std::string{"unset"}
                                         : side(length(*width))) +
                       " x " +
                       (height == nullptr ? std::string{"unset"}
                                          : side(length(*height))) +
                       ")";
            }
            size = std::move(text);
        }
        bool inserted = false;
        for (const svg_editor::ir::Property& property : entity.properties) {
            if (dimension_names().contains(property.name)) {
                if (!inserted) {
                    properties.push_back({"", size});
                    inserted = true;
                }
                continue;
            }
            if (!inserted && property.name == "viewBox") {
                properties.push_back({"", size});
                inserted = true;
            }
            properties.push_back(property);
        }
        if (!inserted) properties.push_back({"", size});
        return properties;
    }

    if (entity.type == "svg:text" || entity.type == "svg:tspan") {
        const auto x = find("x");
        const auto y = find("y");
        if (x != nullptr && y != nullptr) {
            properties.push_back(
                {"", "(" + to_text(length(*x)) + "," + to_text(length(*y)) + ")"});
        }
        for (const svg_editor::ir::Property& property : entity.properties) {
            if (x != nullptr && y != nullptr &&
                text_coordinate_names().contains(property.name)) {
                continue;
            }
            properties.push_back(property);
        }
        return properties;
    }
    return entity.properties;
}

}  // namespace

std::string render(const svg_editor::ir::TreeView& view) {
    std::vector<bool> followed(1, false);
    std::string out;
    for (std::size_t index = 0; index < view.rows.size(); ++index) {
        const svg_editor::ir::TreeRow& row = view.rows[index];
        std::string prefix;
        if (index > 0) {
            followed.resize(row.depth + 1, false);
            followed[row.depth] = !row.last;
            for (std::size_t level = 1; level < row.depth; ++level) {
                prefix += followed[level] ? "\xE2\x94\x82   " : "    ";
            }
            prefix += row.last ? "\xE2\x94\x94\xE2\x94\x80\xE2\x94\x80 "
                               : "\xE2\x94\x9C\xE2\x94\x80\xE2\x94\x80 ";
        }
        if (index > 0) out += '\n';
        out += prefix;
        out += row.brief;
    }
    return out;
}

std::string render(const svg_editor::ir::BriefView& view) {
    return view.text;
}

std::string render(const svg_editor::ir::ChildrenView& view) {
    std::string out;
    for (const svg_editor::ir::Entity& child : view.children) {
        if (!out.empty()) out += '\n';
        out += svg_editor::ir::entity_brief(child);
    }
    return out;
}

std::string render(const svg_editor::ir::NodeView& view) {
    std::string out = svg_editor::ir::entity_name(view.entity);
    if (view.parent) {
        out += "  parent=" + svg_editor::ir::entity_name(*view.parent);
    }
    if (!view.parent) {
        const std::string details = svg_editor::ir::entity_details(view.entity);
        return details.empty() ? out : out + " " + details;
    }

    std::string geometry;
    std::string class_line;
    std::string text_style;
    std::vector<std::string> lines;
    for (const svg_editor::ir::Property& property : display_properties(view.entity)) {
        const std::string value = property_text(property);
        switch (display_class_of(property.name)) {
            case DisplayClass::Class:
                class_line = value;
                break;
            case DisplayClass::TextStyle:
                if (!text_style.empty()) text_style += " ";
                text_style += value;
                break;
            case DisplayClass::Geometric:
                if (!geometry.empty()) geometry += " ";
                geometry += value;
                break;
            case DisplayClass::Other:
                lines.push_back(value);
                break;
        }
    }
    if (!text_style.empty()) {
        if (!geometry.empty()) geometry += " ";
        geometry += text_style;
    }
    if (!geometry.empty()) lines.insert(lines.begin(), geometry);
    if (!class_line.empty()) lines.insert(lines.begin(), class_line);
    const std::string transform = transform_text(view.entity.transform);
    if (!transform.empty()) lines.push_back("transform=" + transform);
    if (!view.entity.text.empty()) lines.push_back("text=" + quoted(view.entity.text));
    for (const std::string& line : lines) out += "\n  " + line;
    return out;
}

std::string render(const svg_editor::ir::PropertyView& view) {
    if (!view.value) return view.property.node + "." + view.property.name + "=unset";
    return view.property.node + "." + view.property.name + "=" +
           ir_value_text(*view.value);
}

std::string render(const svg_editor::ir::ChangeView& view) {
    const std::string node = view.node.is_root() ? "svg" : view.node.id;
    return node + ".changed=" + (view.changed ? "true" : "false");
}

std::string render(const svg_editor::ir::DirectoryView& view) {
    if (view.entries.empty()) return "(empty directory)";

    std::string out;
    for (const svg_editor::ir::DirectoryEntry& entry : view.entries) {
        if (!out.empty()) out += '\n';
        switch (entry.kind) {
            case svg_editor::ir::DirectoryKind::Directory:
                out += "[DIR]  ";
                break;
            case svg_editor::ir::DirectoryKind::File:
                out += "[FILE]  ";
                break;
            case svg_editor::ir::DirectoryKind::Other:
                out += "[OTHER]  ";
                break;
        }
        out += entry.name;
    }
    return out;
}

std::string render(const svg_editor::ir::HistoryView& view) {
    const std::size_t checkpoints = view.depth + 1;
    std::vector<bool> selected(checkpoints, view.limit >= checkpoints - 1);
    if (view.limit < checkpoints - 1 && view.limit != 0) {
        selected[view.position] = true;
        const std::size_t above_target = view.limit / 2;
        std::size_t above = std::min(above_target, view.depth - view.position);
        std::size_t below = std::min(view.limit - above, view.position);
        std::size_t remaining = view.limit - above - below;
        const std::size_t extra_below = std::min(remaining, view.position - below);
        below += extra_below;
        remaining -= extra_below;
        const std::size_t extra_above =
            std::min(remaining, view.depth - view.position - above);
        above += extra_above;
        for (std::size_t offset = 1; offset <= above; ++offset) {
            selected[view.position + offset] = true;
        }
        for (std::size_t offset = 1; offset <= below; ++offset) {
            selected[view.position - offset] = true;
        }
    }
    if (view.limit < checkpoints - 1) {
        selected[0] = true;
        selected[view.position] = true;
        selected[view.depth] = true;
    }

    struct Row {
        std::size_t position;
        CommitId commit;
        std::string summary;
    };
    std::unordered_map<std::size_t, const svg_editor::ir::HistoryEntryView*>
        entries_by_position;
    entries_by_position.reserve(view.entries.size());
    for (const svg_editor::ir::HistoryEntryView& entry : view.entries) {
        entries_by_position.try_emplace(entry.position, &entry);
    }
    std::vector<Row> rows;
    for (std::size_t position = view.depth; position != 0; --position) {
        if (!selected[position]) continue;
        const auto entry = entries_by_position.find(position);
        if (entry != entries_by_position.end()) {
            rows.push_back(Row{position, entry->second->commit,
                               entry->second->summary});
        }
    }
    if (view.baseline != 0) rows.push_back(Row{0, view.baseline, "baseline"});

    std::size_t commit_width = 0;
    for (const Row& row : rows) {
        commit_width = std::max(commit_width, std::to_string(row.commit).size());
    }
    auto append_commit = [commit_width](std::string& out, CommitId commit) {
        const std::string text = std::to_string(commit);
        out.append(commit_width - text.size(), ' ');
        out += text;
    };

    std::string out;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const Row& row = rows[index];
        if (index > 0) {
            const std::size_t folded =
                rows[index - 1].position > row.position
                    ? rows[index - 1].position - row.position - 1
                    : 0;
            if (folded != 0) {
                out += "\n... " + std::to_string(folded);
                out += folded == 1 ? " commit folded ..." : " commits folded ...";
            }
        }
        if (!out.empty()) out += '\n';
        append_commit(out, row.commit);
        out += "  " + row.summary;
        if (row.commit == view.head) out += " (HEAD)";
    }
    return out.empty() ? "no history" : out;
}

std::string render(const svg_editor::ir::Report& report) {
    std::string out;
    if (!report.summary.empty()) {
        out = report.summary;
    } else {
        out = report.target ? svg_editor::ir::entity_name(*report.target)
                            : report.operation;
        if (report.parent) {
            out += " in " + svg_editor::ir::entity_name(*report.parent);
        }
        if (!report.properties.empty()) {
            out += ":";
            for (const svg_editor::ir::Property& property : report.properties) {
                out += " " + property.name + "=" + ir_value_text(property.value);
            }
        }
    }
    if (report.timeline) {
        const std::string timeline = render(*report.timeline);
        if (!timeline.empty()) out += "\n" + timeline;
    }
    return out;
}

std::string render(const svg_editor::ir::Failure& failure) {
    const std::string owner =
        failure.plugin.empty() ? std::string{} : "plugin " + quoted(failure.plugin) + ": ";
    return "error: " + owner + failure.message;
}

std::string render(const svg_editor::interpreter::Result& result) {
    return std::visit(
        [](const auto& value) -> std::string {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, svg_editor::ir::View>) {
                return std::visit(
                    [](const auto& view) -> std::string { return render(view); }, value);
            } else {
                return render(value);
            }
        },
        result.result);
}
