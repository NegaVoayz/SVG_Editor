#include <cstdint>
#include <cstdio>
#include <array>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include "Ir.hh"
#include "Operation.hh"
#include "Read.hh"

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

svg_editor::ir::Entity trace_entity(std::string id) {
    return svg_editor::ir::Entity{
        std::move(id), "svg:g", "g", {}, {}, {}};
}

class TraceFlow final : public svg_editor::ir::ReadFlow {
public:
    svg_editor::ir::Result execute(
        const svg_editor::ir::Operation& operation) override {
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

    std::vector<svg_editor::ir::OperationKind> operations;
    std::vector<bool> raw_projection;
};

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    using namespace svg_editor;

    static_assert(std::variant_size_v<ir::ResourceRef> == 4);
    static_assert(std::is_same_v<std::variant_alternative_t<0, ir::ResourceRef>,
                                 ir::FileRef>);
    static_assert(std::is_same_v<std::variant_alternative_t<1, ir::ResourceRef>,
                                 ir::TreeRef>);
    static_assert(std::is_same_v<std::variant_alternative_t<2, ir::ResourceRef>,
                                 ir::NodeRef>);
    static_assert(std::is_same_v<std::variant_alternative_t<3, ir::ResourceRef>,
                                 ir::PropertyRef>);
    static_assert(static_cast<int>(ir::Level::Property) == 3);

    struct Sample {
        ir::Operation operation;
        ir::OperationKind kind;
        ir::Access access;
        ir::Level level;
    };
    const Sample samples[]{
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
        {ir::SetProperty{}, ir::OperationKind::SetProperty, ir::Access::ReadWrite,
         ir::Level::Property},
        {ir::ReadProperty{}, ir::OperationKind::ReadProperty, ir::Access::Read,
         ir::Level::Property},
        {ir::WriteProperty{}, ir::OperationKind::WriteProperty, ir::Access::Write,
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
        {ir::ShowChildren{}, ir::OperationKind::ShowChildren, ir::Access::Read,
         ir::Level::Node},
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
    };
    static_assert(std::variant_size_v<ir::Operation> == std::size(samples));
    static_assert(ir::Move::kind == ir::OperationKind::Move);
    static_assert(ir::Move::access == ir::Access::ReadWrite);
    static_assert(ir::Move::level == ir::Level::Node);
    static_assert(static_cast<int>(ir::OperationKind::HasChanged) == 22);
    static_assert(static_cast<int>(ir::OperationKind::Brief) == 23);
    static_assert(static_cast<int>(ir::OperationKind::ListDirectory) == 24);
    static_assert(static_cast<int>(ir::OperationKind::ShowChildren) == 4);
    static_assert(ir::HasChanged::access == ir::Access::Read);
    static_assert(ir::HasChanged::level == ir::Level::Node);
    for (const Sample& sample : samples) {
        CHECK(ir::operation_kind(sample.operation) == sample.kind);
        CHECK(ir::operation_access(sample.operation) == sample.access);
        CHECK(ir::operation_level(sample.operation) == sample.level);
    }

    CHECK(ir::valid_type_id("svg-editor.box"));
    CHECK(ir::valid_type_id("svg:rect"));
    CHECK(!ir::valid_type_id("box"));
    CHECK(!ir::valid_type_id(".box"));
    CHECK(!ir::valid_type_id("svg-editor."));
    CHECK(!ir::valid_type_id("svg editor.box"));

    CHECK(ir::matches_kind(ir::ValueKind::Text, std::string{"text"}));
    CHECK(ir::matches_kind(ir::ValueKind::Boolean, true));
    CHECK(ir::matches_kind(ir::ValueKind::Integer, std::int64_t{3}));
    CHECK(ir::matches_kind(ir::ValueKind::Number, 1.5));
    CHECK(ir::matches_kind(
        ir::ValueKind::Length,
        LengthPercentage{Length{1.0F, Length::Unit::UserUnit}}));
    CHECK(ir::matches_kind(
        ir::ValueKind::Paint,
        Paint{Color{Color::Named{Color::NamedColorId::Red}}}));
    CHECK(ir::matches_kind(ir::ValueKind::Transform, Transform{}));
    CHECK(ir::matches_kind(
        ir::ValueKind::Points,
        std::vector<Shape::Point>{
            {Length{0.0F, Length::Unit::UserUnit},
             Length{0.0F, Length::Unit::UserUnit}}}));
    CHECK(ir::matches_kind(ir::ValueKind::ViewBox,
                           Container::ViewBox{0.0F, 0.0F, 1.0F, 1.0F}));
    CHECK(ir::matches_kind(ir::ValueKind::TextAnchor, Text::Anchor::Middle));
    CHECK(!ir::matches_kind(ir::ValueKind::Length, std::string{"1"}));

    const ir::TypeDescriptor descriptor{
        "test.type",
        "test.type",
        "test",
        {{"name", ir::ValueKind::Text},
         {"enabled", ir::ValueKind::Boolean},
         {"count", ir::ValueKind::Integer},
         {"ratio", ir::ValueKind::Number},
         {"length", ir::ValueKind::Length},
         {"paint", ir::ValueKind::Paint},
         {"transform", ir::ValueKind::Transform}},
    };
    CHECK(!ir::validate_schema(descriptor).has_value());

    ir::Entity entity;
    entity.id = "sample";
    entity.type = descriptor.id;
    entity.display_name = descriptor.display_name;
    entity.properties = {
        {"name", std::string{"ok"}},
        {"enabled", true},
        {"count", std::int64_t{2}},
        {"ratio", 0.5},
        {"length", LengthPercentage{Length{2.0F, Length::Unit::Px}}},
        {"paint", Paint{Color{Color::Named{Color::NamedColorId::Blue}}}},
        {"transform", Transform{}},
    };
    CHECK(!ir::validate_entity(descriptor, entity).has_value());

    entity.properties.push_back({"name", true});
    CHECK(ir::validate_entity(descriptor, entity).has_value());
    entity.properties.back().value = std::string{"duplicate"};
    CHECK(ir::validate_entity(descriptor, entity).has_value());
    entity.properties.pop_back();
    entity.properties.push_back({"undeclared", std::string{"x"}});
    CHECK(ir::validate_entity(descriptor, entity).has_value());

    CHECK(ir::validate_schema(
              ir::TypeDescriptor{"invalid", "invalid", "bad", {}})
              .has_value());
    CHECK(ir::validate_schema(
              ir::TypeDescriptor{"test.type", "bad", "test", {}})
              .has_value());
    CHECK(ir::validate_schema(
              ir::TypeDescriptor{"test.type", "test.type", "test",
                                 {{"same", ir::ValueKind::Text},
                                  {"same", ir::ValueKind::Integer}}})
              .has_value());

    const ir::Result report{ir::ResultKind::View,
                            ir::Report{ir::ResultKind::View, "show", std::nullopt,
                                       std::nullopt, {}, 0, "shown", std::nullopt}};
    const ir::Result failure{ir::ResultKind::Unknown,
                             ir::Failure{"plugin", "code", "failure"}};
    CHECK(report.ok());
    CHECK(!failure.ok());

    TraceFlow node_trace;
    const ir::Result node = ir::read_node(
        node_trace, ir::EntityRef::named("a"));
    CHECK(node.ok());
    const bool node_reads_share_brief =
        node_trace.operations ==
        std::vector<ir::OperationKind>{ir::OperationKind::ShowNode,
                                       ir::OperationKind::Brief};
    CHECK(node_reads_share_brief);
    CHECK((node_trace.raw_projection ==
           std::vector<bool>{false, false}));
    const auto* node_result = std::get_if<ir::View>(&node.result);
    const auto* shown = node_result == nullptr
                            ? nullptr
                            : std::get_if<ir::NodeView>(node_result);
    CHECK(shown != nullptr && shown->brief == "brief<a>");

    TraceFlow tree_trace;
    const ir::Result tree = ir::read_tree(tree_trace);
    CHECK(tree.ok());
    const bool tree_reads_are_explicit =
        tree_trace.operations ==
        std::vector<ir::OperationKind>{
            ir::OperationKind::ShowNode, ir::OperationKind::Brief,
            ir::OperationKind::ShowChildren, ir::OperationKind::Brief,
            ir::OperationKind::ShowChildren, ir::OperationKind::Brief,
            ir::OperationKind::ShowChildren};
    CHECK(tree_reads_are_explicit);
    CHECK((tree_trace.raw_projection ==
           std::vector<bool>{true, true, true, true, true, true, true}));
    const auto* tree_result = std::get_if<ir::View>(&tree.result);
    const auto* rows = tree_result == nullptr
                           ? nullptr
                           : std::get_if<ir::TreeView>(tree_result);
    CHECK(rows != nullptr && rows->rows.size() == 3);
    if (rows != nullptr && rows->rows.size() == 3) {
        CHECK(rows->rows[0].brief == "brief<>");
        CHECK(rows->rows[1].brief == "brief<a>");
        CHECK(rows->rows[1].depth == 1);
        CHECK(rows->rows[2].brief == "brief<b>");
    }

    const ir::Result directory{
        ir::ResultKind::View,
        ir::View{ir::DirectoryView{
            "C:/work",
            {{"docs", ir::DirectoryKind::Directory},
             {"demo.svg", ir::DirectoryKind::File}}}}};
    CHECK(directory.ok());
    const auto* listing = std::get_if<ir::View>(&directory.result);
    const auto* entries =
        listing == nullptr ? nullptr : std::get_if<ir::DirectoryView>(listing);
    CHECK(entries != nullptr && entries->entries.size() == 2);

    return failures == 0 ? 0 : 1;
}
