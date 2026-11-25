#include <cstdint>
#include <cstdio>
#include <string>

#include "Ir.hh"

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

int main() {
    using namespace svg_editor;
    CHECK(ir::valid_type_id("svg-editor.box"));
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
    CHECK(!ir::matches_kind(ir::ValueKind::Length, std::string{"1"}));

    const ir::TypeDescriptor descriptor{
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

    CHECK(ir::validate_schema(ir::TypeDescriptor{"invalid", "bad", {}}).has_value());
    CHECK(ir::validate_schema(
              ir::TypeDescriptor{"test.type", "test",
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

    return failures == 0 ? 0 : 1;
}
