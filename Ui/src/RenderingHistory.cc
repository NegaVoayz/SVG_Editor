#include <algorithm>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "Rendering.hh"

namespace {

struct Row {
    std::size_t position;
    CommitId commit;
    std::string summary;
};

bool fully_selected(const svg_editor::ir::HistoryView& view,
                    std::size_t checkpoints) {
    return view.limit >= checkpoints - 1 || view.limit == 0;
}

void select_above(std::vector<bool>& selected, std::size_t position,
                  std::size_t above) {
    for (std::size_t offset = 1; offset <= above; ++offset) {
        selected[position + offset] = true;
    }
}

void select_below(std::vector<bool>& selected, std::size_t position,
                  std::size_t below) {
    for (std::size_t offset = 1; offset <= below; ++offset) {
        selected[position - offset] = true;
    }
}

std::vector<bool> selected_positions(const svg_editor::ir::HistoryView& view) {
    const std::size_t checkpoints = view.depth + 1;
    std::vector<bool> selected(checkpoints,
                               view.limit >= checkpoints - 1);
    if (fully_selected(view, checkpoints)) return selected;

    selected[view.position] = true;
    const std::size_t above_target = view.limit / 2;
    std::size_t above = std::min(above_target, view.depth - view.position);
    std::size_t below = std::min(view.limit - above, view.position);
    std::size_t remaining = view.limit - above - below;
    const std::size_t extra_below =
        std::min(remaining, view.position - below);
    below += extra_below;
    remaining -= extra_below;
    above += std::min(remaining, view.depth - view.position - above);
    select_above(selected, view.position, above);
    select_below(selected, view.position, below);
    selected[0] = true;
    selected[view.position] = true;
    selected[view.depth] = true;
    return selected;
}

std::unordered_map<std::size_t, const svg_editor::ir::HistoryEntryView*>
entries_by_position(const svg_editor::ir::HistoryView& view) {
    std::unordered_map<std::size_t,
                       const svg_editor::ir::HistoryEntryView*>
        entries;
    entries.reserve(view.entries.size());
    for (const svg_editor::ir::HistoryEntryView& entry : view.entries) {
        entries.try_emplace(entry.position, &entry);
    }
    return entries;
}

void append_visible_row(
    std::vector<Row>& rows, const std::vector<bool>& selected,
    const std::unordered_map<
        std::size_t, const svg_editor::ir::HistoryEntryView*>& entries,
    std::size_t position) {
    if (!selected[position]) return;
    const auto entry = entries.find(position);
    if (entry != entries.end()) {
        rows.push_back(
            Row{position, entry->second->commit, entry->second->summary});
    }
}

std::vector<Row> visible_rows(
    const svg_editor::ir::HistoryView& view,
    const std::unordered_map<
        std::size_t, const svg_editor::ir::HistoryEntryView*>& entries) {
    const std::vector<bool> selected = selected_positions(view);
    std::vector<Row> rows;
    for (std::size_t position = view.depth; position != 0; --position) {
        append_visible_row(rows, selected, entries, position);
    }
    if (view.baseline != 0) {
        rows.push_back(Row{0, view.baseline, "baseline"});
    }
    return rows;
}

std::size_t commit_width(const std::vector<Row>& rows) {
    std::size_t width = 0;
    for (const Row& row : rows) {
        width = std::max(width, std::to_string(row.commit).size());
    }
    return width;
}

void append_commit(std::string& out, CommitId commit, std::size_t width) {
    const std::string text = std::to_string(commit);
    out.append(width - text.size(), ' ');
    out += text;
}

std::size_t folded_between(const Row& previous, const Row& current) {
    return previous.position > current.position
               ? previous.position - current.position - 1
               : 0;
}

void append_folded(std::string& out, const Row& previous, const Row& current) {
    const std::size_t folded = folded_between(previous, current);
    if (folded == 0) return;
    out += "\n... " + std::to_string(folded);
    out += folded == 1 ? " commit folded ..." : " commits folded ...";
}

void append_head(std::string& out, const svg_editor::ir::HistoryView& view,
                 const Row& row) {
    if (row.commit == view.head) out += " (HEAD)";
}

}  // namespace

void append_row(std::string& out, const svg_editor::ir::HistoryView& view,
                const std::vector<Row>& rows, std::size_t index,
                std::size_t width) {
    const Row& row = rows[index];
    if (index > 0) append_folded(out, rows[index - 1], row);
    if (!out.empty()) out += '\n';
    append_commit(out, row.commit, width);
    out += "  " + row.summary;
    append_head(out, view, row);
}

std::string render(const svg_editor::ir::HistoryView& view) {
    const std::vector<Row> rows =
        visible_rows(view, entries_by_position(view));
    const std::size_t width = commit_width(rows);
    std::string out;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        append_row(out, view, rows, index, width);
    }
    return out.empty() ? "no history" : out;
}
