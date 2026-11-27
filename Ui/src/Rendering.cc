#include "Rendering.hh"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "Brief.hh"
#include "TextValue.hh"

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
    Geometric,
    Class,
    TextStyle,
    Other,
};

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

DisplayClass display_class_of(std::string_view name) {
    const auto found = display_classes().find(name);
    return found == display_classes().end() ? DisplayClass::Other
                                            : found->second;
}

std::string value_text(const svg_editor::ir::Value& value) {
    return display_value_text(value);
}

void append_fragment(std::string& target, const std::string& fragment) {
    if (!target.empty()) target += ' ';
    target += fragment;
}

struct NodeBody {
    std::string class_line;
    std::string geometry;
    std::vector<std::string> other_lines;

    void append_class(std::string value) { class_line = std::move(value); }
    void append_geometric(std::string value) {
        append_fragment(geometry, value);
    }
    void append_text_style(std::string value) {
        append_fragment(geometry, value);
    }
    void append_other(std::string value) {
        other_lines.push_back(std::move(value));
    }

    void append(DisplayClass display_class, std::string value) {
        using Append = void (NodeBody::*)(std::string);
        static constexpr std::array<Append, 4> appends{
            &NodeBody::append_geometric,
            &NodeBody::append_class,
            &NodeBody::append_text_style,
            &NodeBody::append_other,
        };
        (this->*appends[static_cast<std::size_t>(display_class)])(
            std::move(value));
    }
};

void append_nonempty(std::vector<std::string>& lines,
                     const std::string& value) {
    if (!value.empty()) lines.push_back(value);
}

std::vector<std::string> node_lines(const svg_editor::ir::NodeView& view) {
    NodeBody body;
    for (const svg_editor::ir::Property& property :
         svg_editor::ir::display_properties(view.entity)) {
        body.append(display_class_of(property.name),
                    svg_editor::ir::property_display_text(property));
    }

    std::vector<std::string> lines;
    append_nonempty(lines, body.class_line);
    append_nonempty(lines, body.geometry);
    lines.insert(lines.end(), body.other_lines.begin(), body.other_lines.end());
    const std::string transform =
        transform_text(view.entity.transform);
    append_nonempty(lines, transform.empty() ? std::string{}
                                              : "transform=" + transform);
    append_nonempty(lines, view.entity.text.empty()
                               ? std::string{}
                               : "text=" + svg_editor::ir::quoted(
                                                 view.entity.text));
    return lines;
}

std::string render_node_body(const svg_editor::ir::NodeView& view) {
    std::string out;
    for (const std::string& line : node_lines(view)) out += "\n  " + line;
    return out;
}

std::string render_root_node(const svg_editor::ir::NodeView& view) {
    const std::string details = svg_editor::ir::entity_details(view.entity);
    return details.empty() ? svg_editor::ir::entity_name(view.entity)
                           : svg_editor::ir::entity_name(view.entity) +
                                 " " + details;
}

std::string render_view(const svg_editor::ir::View& view) {
    return std::visit([](const auto& value) { return render(value); }, view);
}

std::string tree_branch(bool last) {
    return last ? "\xE2\x94\x94\xE2\x94\x80\xE2\x94\x80 "
                : "\xE2\x94\x9C\xE2\x94\x80\xE2\x94\x80 ";
}

std::string tree_level_prefix(bool followed) {
    return followed ? "\xE2\x94\x82   " : "    ";
}

std::string tree_prefix(const svg_editor::ir::TreeRow& row,
                        const std::vector<bool>& followed,
                        std::size_t index) {
    if (index == 0) return {};
    std::string prefix;
    for (std::size_t level = 1; level < row.depth; ++level) {
        prefix += tree_level_prefix(followed[level]);
    }
    return prefix + tree_branch(row.last);
}

void separate_tree_row(std::string& out, std::size_t index) {
    if (index > 0) out += '\n';
}

std::string target_heading(const svg_editor::ir::Report& report) {
    if (report.target) return svg_editor::ir::entity_name(*report.target);
    return report.operation;
}

void append_report_parent(std::string& out,
                          const svg_editor::ir::Report& report) {
    if (report.parent) {
        out += " in " + svg_editor::ir::entity_name(*report.parent);
    }
}

void append_report_properties(std::string& out,
                              const svg_editor::ir::Report& report) {
    if (report.properties.empty()) return;
    out += ":";
    for (const svg_editor::ir::Property& property : report.properties) {
        out += " " + property.name + "=" + value_text(property.value);
    }
}

std::string report_base_text(const svg_editor::ir::Report& report) {
    if (!report.summary.empty()) return report.summary;
    std::string out = target_heading(report);
    append_report_parent(out, report);
    append_report_properties(out, report);
    return out;
}

void append_report_timeline(std::string& out,
                            const svg_editor::ir::Report& report) {
    if (!report.timeline) return;
    const std::string timeline = render(*report.timeline);
    if (!timeline.empty()) out += "\n" + timeline;
}

struct ResultRenderer {
    std::string operator()(const svg_editor::ir::View& view) const {
        return render_view(view);
    }
    std::string operator()(const svg_editor::ir::Report& report) const {
        return render(report);
    }
    std::string operator()(const svg_editor::ir::Failure& failure) const {
        return render(failure);
    }
};

}  // namespace

std::string render(const svg_editor::ir::TreeView& view) {
    std::vector<bool> followed(1, false);
    std::string out;
    for (std::size_t index = 0; index < view.rows.size(); ++index) {
        const svg_editor::ir::TreeRow& row = view.rows[index];
        followed.resize(row.depth + 1, false);
        followed[row.depth] = !row.last;
        separate_tree_row(out, index);
        out += tree_prefix(row, followed, index);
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
    if (!view.parent) return render_root_node(view);
    out += "  parent=" + svg_editor::ir::entity_name(*view.parent);
    return out + render_node_body(view);
}

std::string render(const svg_editor::ir::PropertyView& view) {
    if (!view.value) return view.property.node + "." + view.property.name + "=unset";
    return view.property.node + "." + view.property.name + "=" +
           value_text(*view.value);
}

std::string render(const svg_editor::ir::ChangeView& view) {
    const std::string node = view.node.is_root() ? "svg" : view.node.id;
    return node + ".changed=" + (view.changed ? "true" : "false");
}

std::string render(const svg_editor::ir::DirectoryView& view) {
    if (view.entries.empty()) return "(empty directory)";
    static constexpr std::array<std::string_view, 3> labels{
        "[DIR]  ", "[FILE]  ", "[OTHER]  "};
    std::string out;
    for (const svg_editor::ir::DirectoryEntry& entry : view.entries) {
        if (!out.empty()) out += '\n';
        out += labels[static_cast<std::size_t>(entry.kind)];
        out += entry.name;
    }
    return out;
}

std::string render(const svg_editor::ir::Report& report) {
    std::string out = report_base_text(report);
    append_report_timeline(out, report);
    return out;
}

std::string render(const svg_editor::ir::Failure& failure) {
    const std::string owner = failure.plugin.empty()
                                  ? std::string{}
                                  : "plugin " +
                                        svg_editor::ir::quoted(failure.plugin) +
                                        ": ";
    return "error: " + owner + failure.message;
}

std::string render(const svg_editor::ir::Result& result) {
    return std::visit(ResultRenderer{}, result.result);
}
