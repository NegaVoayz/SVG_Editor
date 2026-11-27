#include <type_traits>

#include "ir_test_shared.hh"

namespace {

using namespace svg_editor;

void check_resource_types() {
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
}

void check_operation_contracts() {
    static_assert(std::variant_size_v<ir::Operation> == 24);
    static_assert(ir::Move::kind == ir::OperationKind::Move);
    static_assert(ir::Move::access == ir::Access::ReadWrite);
    static_assert(ir::Move::level == ir::Level::Node);
    static_assert(static_cast<int>(ir::OperationKind::HasChanged) == 21);
    static_assert(static_cast<int>(ir::OperationKind::Brief) == 22);
    static_assert(static_cast<int>(ir::OperationKind::ListDirectory) == 23);
    static_assert(static_cast<int>(ir::OperationKind::ShowChildren) == 4);
    static_assert(ir::HasChanged::access == ir::Access::Read);
    static_assert(ir::HasChanged::level == ir::Level::Node);
    for (const auto& sample : ir_test::samples()) {
        CHECK(ir::operation_kind(sample.operation) == sample.kind);
        CHECK(ir::operation_access(sample.operation) == sample.access);
        CHECK(ir::operation_level(sample.operation) == sample.level);
    }
}

void check_type_ids() {
    CHECK(ir::valid_type_id("svg-editor.box"));
    CHECK(ir::valid_type_id("svg:rect"));
    CHECK(!ir::valid_type_id("box"));
    CHECK(!ir::valid_type_id(".box"));
    CHECK(!ir::valid_type_id("svg-editor."));
    CHECK(!ir::valid_type_id("svg editor.box"));
}

void check_value_kinds() {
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
    CHECK(ir::matches_kind(
        ir::ValueKind::ViewBox,
        Container::ViewBox{0.0F, 0.0F, 1.0F, 1.0F}));
    CHECK(ir::matches_kind(ir::ValueKind::TextAnchor, Text::Anchor::Middle));
    CHECK(!ir::matches_kind(ir::ValueKind::Length, std::string{"1"}));
}

ir::TypeDescriptor descriptor() {
    return ir::TypeDescriptor{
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
}

ir::Entity valid_entity() {
    ir::Entity entity;
    entity.id = "sample";
    entity.type = "test.type";
    entity.display_name = "test";
    entity.properties = {
        {"name", std::string{"ok"}},
        {"enabled", true},
        {"count", std::int64_t{2}},
        {"ratio", 0.5},
        {"length", LengthPercentage{Length{2.0F, Length::Unit::Px}}},
        {"paint", Paint{Color{Color::Named{Color::NamedColorId::Blue}}}},
        {"transform", Transform{}},
    };
    return entity;
}

void check_entity_schema() {
    const ir::TypeDescriptor schema = descriptor();
    CHECK(!ir::validate_schema(schema).has_value());
    ir::Entity entity = valid_entity();
    CHECK(!ir::validate_entity(schema, entity).has_value());
    entity.properties.push_back({"name", true});
    CHECK(ir::validate_entity(schema, entity).has_value());
    entity.properties.back().value = std::string{"duplicate"};
    CHECK(ir::validate_entity(schema, entity).has_value());
    entity.properties.pop_back();
    entity.properties.push_back({"undeclared", std::string{"x"}});
    CHECK(ir::validate_entity(schema, entity).has_value());
}

void check_invalid_schemas() {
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
}

void check_results() {
    const ir::Result report{
        ir::ResultKind::View,
        ir::Report{ir::ResultKind::View, "show", std::nullopt, std::nullopt,
                   {}, 0, "shown", std::nullopt}};
    const ir::Result failure{
        ir::ResultKind::Unknown,
        ir::Failure{"plugin", "code", "failure"}};
    CHECK(report.ok());
    CHECK(!failure.ok());
}

}  // namespace

int main() {
    check_resource_types();
    check_operation_contracts();
    check_type_ids();
    check_value_kinds();
    check_entity_schema();
    check_invalid_schemas();
    check_results();
    check_reads();
    return ir_test::failures == 0 ? 0 : 1;
}
