#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Ir.hh"
#include "IrValidation.hh"
#include "Operation.hh"
#include "Read.hh"

void check_reads();

namespace ir_test {

inline int failures = 0;

inline void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

inline svg_editor::ir::Entity trace_entity(std::string id) {
    return svg_editor::ir::Entity{
        std::move(id), "svg:g", "g", {}, {}, {}};
}

struct TraceFlow {
    svg_editor::ir::Result execute(
        const svg_editor::ir::Operation& operation) {
        operations.push_back(svg_editor::ir::operation_kind(operation));
        using namespace svg_editor;
        if (const auto* show = std::get_if<ir::Show>(&operation)) {
            raw_projection.push_back(show->raw);
            return ir::Result{
                ir::ResultKind::View,
                ir::View{ir::NodeView{trace_entity(show->node.id),
                                      std::nullopt}}};
        }
        if (const auto* brief = std::get_if<ir::Brief>(&operation)) {
            raw_projection.push_back(brief->raw);
            return ir::Result{
                ir::ResultKind::View,
                ir::View{ir::BriefView{
                    brief->node, "brief<" + brief->node.id + ">"}}};
        }
        if (const auto* children =
                std::get_if<ir::ShowChildren>(&operation)) {
            raw_projection.push_back(children->raw);
            ir::ChildrenView view{trace_entity(children->node.id), {}};
            if (children->node.is_root()) {
                view.children.push_back(trace_entity("a"));
                view.children.push_back(trace_entity("b"));
            }
            return ir::Result{ir::ResultKind::View,
                              ir::View{std::move(view)}};
        }
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "unexpected", "unexpected trace operation"}};
    }

    static svg_editor::ir::Result callback(
        void* context, const svg_editor::ir::Operation& operation) {
        return static_cast<TraceFlow*>(context)->execute(operation);
    }

    std::vector<svg_editor::ir::OperationKind> operations;
    std::vector<bool> raw_projection;
};

struct Sample {
    svg_editor::ir::Operation operation;
    svg_editor::ir::OperationKind kind;
    svg_editor::ir::Access access;
    svg_editor::ir::Level level;
};

inline const auto& samples() {
    using namespace svg_editor;
    static const std::array<Sample, 24> values{{
        {ir::CreateNode{"", "svg:g"}, ir::OperationKind::CreateNode,
         ir::Access::ReadWrite, ir::Level::Tree},
        {ir::Delete{}, ir::OperationKind::Delete, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::Move{}, ir::OperationKind::Move, ir::Access::ReadWrite,
         ir::Level::Node},
        {ir::ScaleBy{}, ir::OperationKind::Scale, ir::Access::ReadWrite,
         ir::Level::Node},
        {ir::Group{}, ir::OperationKind::Group, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::Ungroup{}, ir::OperationKind::Ungroup, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::AddTo{}, ir::OperationKind::AddTo, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::Front{}, ir::OperationKind::Front, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::Back{}, ir::OperationKind::Back, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::SetProperty{}, ir::OperationKind::SetProperty,
         ir::Access::ReadWrite, ir::Level::Property},
        {ir::ReadProperty{}, ir::OperationKind::ReadProperty, ir::Access::Read,
         ir::Level::Property},
        {ir::Undo{}, ir::OperationKind::Undo, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::Redo{}, ir::OperationKind::Redo, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::Checkout{}, ir::OperationKind::Checkout, ir::Access::ReadWrite,
         ir::Level::Tree},
        {ir::SetCanvas{}, ir::OperationKind::SetCanvas, ir::Access::Write,
         ir::Level::File},
        {ir::Init{}, ir::OperationKind::Init, ir::Access::Write,
         ir::Level::File},
        {ir::Show{}, ir::OperationKind::ShowNode, ir::Access::Read,
         ir::Level::Node},
        {ir::ShowChildren{}, ir::OperationKind::ShowChildren,
         ir::Access::Read, ir::Level::Node},
        {ir::ShowHistory{}, ir::OperationKind::ShowHistory, ir::Access::Read,
         ir::Level::Tree},
        {ir::Read{}, ir::OperationKind::ReadFile, ir::Access::Read,
         ir::Level::File},
        {ir::Save{}, ir::OperationKind::Save, ir::Access::Write,
         ir::Level::File},
        {ir::HasChanged{}, ir::OperationKind::HasChanged, ir::Access::Read,
         ir::Level::Node},
        {ir::Brief{}, ir::OperationKind::Brief, ir::Access::Read,
         ir::Level::Node},
        {ir::ListDirectory{}, ir::OperationKind::ListDirectory,
         ir::Access::Read, ir::Level::File},
    }};
    return values;
}

}  // namespace ir_test

#define CHECK(condition) ir_test::check((condition), #condition, __LINE__)
