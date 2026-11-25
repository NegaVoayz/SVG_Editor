#include "Rendering.hh"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include "Quoting.hh"
#include "SVGNode.hh"

namespace {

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
            else return transform_text(item);
        },
        value);
}

std::string entity_name(const svg_editor::ir::Entity& entity) {
    std::string text = entity.display_name.empty() ? entity.type : entity.display_name;
    if (!entity.id.empty()) text += "#" + quote_if_needed(entity.id);
    return text;
}

std::string property_text(const svg_editor::ir::Property& property) {
    if (property.name.empty() && std::holds_alternative<std::string>(property.value)) {
        return std::get<std::string>(property.value);
    }
    if ((property.name == "xmlns" || property.name == "viewBox") &&
        std::holds_alternative<std::string>(property.value)) {
        return property.name + "=" + quoted(std::get<std::string>(property.value));
    }
    return (property.name.empty() ? std::string{} : property.name + "=") +
           ir_value_text(property.value);
}

std::string entity_details(const svg_editor::ir::Entity& entity) {
    std::string details;
    for (const svg_editor::ir::Property& property : entity.properties) {
        if (!details.empty()) details += " ";
        details += property_text(property);
    }
    if (!entity.text.empty()) {
        if (!details.empty()) details += " ";
        details += "text=" + quoted(entity.text);
    }
    const std::string transform = transform_text(entity.transform);
    if (!transform.empty()) {
        if (!details.empty()) details += " ";
        details += "transform=" + transform;
    }
    return details;
}

std::size_t width_of(std::string_view text) {
    std::size_t width = 0;
    for (const char piece : text) {
        if ((static_cast<unsigned char>(piece) & 0xC0) != 0x80) ++width;
    }
    return width;
}

struct Line {
    std::string prefix;
    std::string name;
    std::string attrs;
};

}  // namespace

std::string render(const svg_editor::ir::TreeView& view) {
    std::vector<Line> lines;
    std::vector<bool> followed(1, false);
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
        lines.push_back(Line{std::move(prefix), entity_name(row.entity),
                             entity_details(row.entity)});
    }

    std::size_t column = 0;
    for (std::size_t index = 1; index < lines.size(); ++index) {
        column = std::max(column, width_of(lines[index].prefix) + lines[index].name.size() + 2);
    }
    std::string out;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        const Line& line = lines[index];
        if (index > 0) out += '\n';
        out += line.prefix + line.name;
        if (!line.attrs.empty()) {
            out.append(index > 0 ? column - (width_of(line.prefix) + line.name.size()) : 1, ' ');
            out += line.attrs;
        }
    }
    return out;
}

std::string render(const svg_editor::ir::NodeView& view) {
    std::string out = entity_name(view.entity);
    if (view.parent) out += "  parent=" + entity_name(*view.parent);
    if (!view.parent) {
        const std::string details = entity_details(view.entity);
        return details.empty() ? out : out + " " + details;
    }

    std::string geometry;
    std::string class_line;
    std::string text_style;
    std::vector<std::string> lines;
    for (const svg_editor::ir::Property& property : view.entity.properties) {
        const bool geometric =
            property.name.empty() || property.name == "x" || property.name == "y" ||
            property.name == "w" || property.name == "h" || property.name == "cx" ||
            property.name == "cy" || property.name == "r" || property.name == "rx" ||
            property.name == "ry" || property.name == "x1" || property.name == "y1" ||
            property.name == "x2" || property.name == "y2" || property.name == "dx" ||
            property.name == "dy";
        const std::string value = property_text(property);
        if (property.name == "class") {
            class_line = value;
        } else if (property.name == "text-anchor" || property.name == "font-size") {
            if (!text_style.empty()) text_style += " ";
            text_style += value;
        } else if (geometric) {
            if (!geometry.empty()) geometry += " ";
            geometry += value;
        } else {
            lines.push_back(value);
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
    std::vector<Row> rows;
    for (std::size_t position = view.depth; position != 0; --position) {
        if (!selected[position]) continue;
        const auto entry =
            std::find_if(view.entries.begin(), view.entries.end(),
                         [position](const svg_editor::ir::HistoryEntryView& item) {
                             return item.position == position;
                         });
        if (entry != view.entries.end()) {
            rows.push_back(Row{position, entry->commit, entry->summary});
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

std::string render(const svg_editor::ir::ZoomView& view) {
    return "zoom " + number_text(view.factor) + "x";
}

std::string render(const svg_editor::ir::TextValue& view) { return view.text; }

std::string render(const svg_editor::ir::Report& report) {
    std::string out;
    if (!report.summary.empty()) {
        out = report.summary;
    } else {
        out = report.target ? entity_name(*report.target) : report.operation;
        if (report.parent) out += " in " + entity_name(*report.parent);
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
