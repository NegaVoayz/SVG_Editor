#include "Interpreter.hh"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "InterpreterHelpers.hh"

namespace svg_editor::interpreter {

using namespace support;

namespace {

ir::ResultKind result_kind(Kind kind) {
    constexpr std::array<std::pair<Kind, ir::ResultKind>, 3> kinds{{
        {Kind::View, ir::ResultKind::View},
        {Kind::Change, ir::ResultKind::Change},
        {Kind::Context, ir::ResultKind::Context},
    }};
    const auto found = std::ranges::find(
        kinds, kind, &std::pair<Kind, ir::ResultKind>::first);
    return found == kinds.end() ? ir::ResultKind::Unknown : found->second;
}

ir::EntityRef entity_ref(const NodeRef& reference) {
    if (std::holds_alternative<RootRef>(reference)) {
        return ir::EntityRef::root();
    }
    if (const auto* id = std::get_if<SvgIdRef>(&reference)) {
        return ir::EntityRef::named(id->name);
    }
    return ir::EntityRef::named(
        "#" + std::to_string(std::get<HandleRef>(reference).id));
}

ir::DirectoryKind directory_kind(DirectoryEntryKind kind) {
    if (kind == DirectoryEntryKind::Directory) {
        return ir::DirectoryKind::Directory;
    }
    if (kind == DirectoryEntryKind::File) return ir::DirectoryKind::File;
    return ir::DirectoryKind::Other;
}

ir::DirectoryView project_directory(const DirectoryView& directory) {
    ir::DirectoryView projected{directory.path, {}};
    projected.entries.reserve(directory.entries.size());
    for (const DirectoryEntryView& entry : directory.entries) {
        projected.entries.push_back(
            ir::DirectoryEntry{entry.name, directory_kind(entry.kind)});
    }
    return projected;
}

}  // namespace

Result Interpreter::from_backend(const Outcome& outcome) {
    const ir::ResultKind kind = result_kind(outcome.kind);
    if (const auto* refusal = std::get_if<Refusal>(&outcome.result)) {
        return Result{kind, translate_refusal(*refusal, kind)};
    }
    if (const auto* event = std::get_if<Event>(&outcome.result)) {
        return Result{kind, translate_event(*event)};
    }
    return Result{kind, project_view(outcome.view())};
}

ir::ResultValue Interpreter::project_view(const View& view) {
    if (std::holds_alternative<ChildrenView>(view)) {
        return project_children_view(std::get<ChildrenView>(view));
    }
    if (std::holds_alternative<NodeView>(view)) {
        return project_node_view(std::get<NodeView>(view));
    }
    if (std::holds_alternative<HistoryView>(view)) {
        return translate_history(std::get<HistoryView>(view));
    }
    if (std::holds_alternative<ChangeView>(view)) {
        const ChangeView& change = std::get<ChangeView>(view);
        return ir::View{
            ir::ChangeView{entity_ref(change.node), change.changed}};
    }
    if (std::holds_alternative<DirectoryView>(view)) {
        return ir::View{
            project_directory(std::get<DirectoryView>(view))};
    }
    return ir::Failure{"", "internal", "unexpected backend view"};
}

ir::ResultValue Interpreter::project_children_view(
    const ChildrenView& view) {
    const auto projected = project_children(view.parent);
    if (!projected) return projected.error();
    return ir::View{*projected};
}

ir::ResultValue Interpreter::project_node_view(const NodeView& view) {
    const auto projected = project_show(view.node);
    if (!projected) return projected.error();
    return ir::View{*projected};
}

}  // namespace svg_editor::interpreter
