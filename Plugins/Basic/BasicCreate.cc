#include "BasicCreate.hh"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BasicCommon.hh"
#include "BasicTypes.hh"
#include "OperationValues.hh"

namespace svg_editor::basic_plugin {

namespace {

constexpr std::string_view polygon_usage =
    "create polygon takes '<id> \"<x,y ...>\" [fill] [in <gid>]', or "
    "'<id> <x> <y> ... [fill] [in <gid>]'";

struct CreateArguments {
    std::vector<std::string> values;
    ir::EntityRef parent = ir::EntityRef::root();
    bool parent_named = false;
};

struct CreationPlan {
    std::string id;
    ir::EntityRef parent;
    bool parent_named = false;
    std::vector<ir::Operation> operations;
};

std::span<const std::string> values_after_phrase(
    interpreter::ParsedCommandView command) {
    const std::span<const std::string> arguments = command.arguments();
    return arguments.empty() ? arguments : arguments.subspan(1);
}

bool parent_tail(std::span<const std::string> arguments) {
    return arguments.size() >= 2 &&
           arguments[arguments.size() - 2] == "in";
}

ir::EntityRef parent_reference(std::string_view word) {
    return word == "/" ? ir::EntityRef::root()
                       : ir::EntityRef::named(std::string{word});
}

std::optional<CreateArguments> split_parent(
    std::span<const std::string> arguments, std::string& error) {
    CreateArguments result;
    result.values.assign(arguments.begin(), arguments.end());
    if (parent_tail(result.values)) {
        result.parent = parent_reference(result.values.back());
        result.parent_named = true;
        result.values.resize(result.values.size() - 2);
    }
    if (result.values.empty()) {
        error = "create needs an element id";
        return std::nullopt;
    }
    return result;
}

bool outside_bounds(const TypeSpec& spec, std::size_t count) {
    return count < spec.required || count > spec.required + spec.optional;
}

std::expected<CreateArguments, ir::Failure> fixed_arguments(
    const TypeSpec& spec, std::span<const std::string> arguments) {
    std::string error;
    std::optional<CreateArguments> values = split_parent(arguments, error);
    if (!values) {
        return std::unexpected(
            ir::Failure{"svg-editor.basic", "parse", std::move(error)});
    }
    if (outside_bounds(spec, values->values.size())) {
        return std::unexpected(
            ir::Failure{"svg-editor.basic", "parse", std::string{spec.usage}});
    }
    return std::move(*values);
}

std::optional<std::string> invalid_length(std::string_view word) {
    if (ir::parse_length(word)) return std::nullopt;
    return "cannot read '" + std::string{word} +
           "' as a length: a finite number with an SVG unit or a percentage";
}

std::optional<std::string> invalid_paint(std::string_view word) {
    if (ir::parse_color(word)) return std::nullopt;
    return "cannot read '" + std::string{word} +
           "' as a fill: #rgb, #rrggbb, rgb(r,g,b), a named colour, none or "
           "currentColor";
}

std::optional<std::string> invalid_lengths(
    const TypeSpec& spec, const CreateArguments& values) {
    for (std::size_t index = 0; index < spec.length_fields.size(); ++index) {
        if (std::optional<std::string> error =
                invalid_length(values.values[index + 1])) {
            return error;
        }
    }
    return std::nullopt;
}

bool has_optional_paint(const TypeSpec& spec, const CreateArguments& values) {
    if (spec.paint.empty()) return false;
    if (spec.optional == 0) {
        return !values.values.empty() &&
               ir::parse_color(values.values.back()).has_value();
    }
    return values.values.size() > spec.required;
}

std::optional<std::string> invalid_fixed_values(
    const TypeSpec& spec, const CreateArguments& values) {
    if (std::optional<std::string> error = invalid_lengths(spec, values)) {
        return error;
    }
    if (!has_optional_paint(spec, values)) return std::nullopt;
    return invalid_paint(values.values.back());
}

std::string joined_values(const std::vector<std::string>& values,
                          std::size_t end) {
    std::string joined;
    for (std::size_t index = 1; index < end; ++index) {
        if (!joined.empty()) joined.push_back(' ');
        joined += values[index];
    }
    return joined;
}

std::optional<std::vector<Shape::Point>> valid_points(
    std::optional<std::vector<Shape::Point>> points) {
    if (!points || points->size() < 3) return std::nullopt;
    return points;
}

std::optional<std::vector<Shape::Point>> polygon_points(
    const std::vector<std::string>& values) {
    std::optional<std::vector<Shape::Point>> points =
        ir::parse_points(joined_values(values, values.size()));
    if (!points && !values.empty() && ir::parse_color(values.back())) {
        points = ir::parse_points(joined_values(values, values.size() - 1));
    }
    return valid_points(std::move(points));
}

std::expected<CreateArguments, ir::Failure> polygon_arguments(
    std::span<const std::string> arguments) {
    std::string error;
    std::optional<CreateArguments> values = split_parent(arguments, error);
    if (!values) {
        return std::unexpected(
            ir::Failure{"svg-editor.basic", "parse", std::move(error)});
    }
    if (values->values.size() < 2) {
        return std::unexpected(ir::Failure{
            "svg-editor.basic", "parse", std::string{polygon_usage}});
    }
    return std::move(*values);
}

CreationPlan base_plan(const TypeSpec& spec, const CreateArguments& values) {
    CreationPlan plan;
    plan.id = values.values.front();
    plan.parent = values.parent;
    plan.parent_named = values.parent_named;
    plan.operations.emplace_back(ir::CreateNode{
        plan.id, std::string{spec.id}, plan.parent, plan.parent_named});
    return plan;
}

void append_lengths(const TypeSpec& spec, const CreateArguments& values,
                    CreationPlan& plan) {
    for (std::size_t index = 0; index < spec.length_fields.size(); ++index) {
        plan.operations.emplace_back(ir::WriteProperty{
            {plan.id, std::string{spec.length_fields[index]}},
            *ir::parse_length(values.values[index + 1])});
    }
}

void append_text(const TypeSpec& spec, const CreateArguments& values,
                 CreationPlan& plan) {
    if (!spec.text) return;
    plan.operations.emplace_back(
        ir::WriteProperty{{plan.id, "content"}, values.values[3]});
}

void append_paint(const TypeSpec& spec, const CreateArguments& values,
                  CreationPlan& plan) {
    if (!has_optional_paint(spec, values)) return;
    plan.operations.emplace_back(ir::WriteProperty{
        {plan.id, std::string{spec.paint}},
        Paint{*ir::parse_color(values.values.back())}});
}

std::expected<CreationPlan, ir::Failure> fixed_plan(
    const TypeSpec& spec, std::span<const std::string> arguments) {
    std::expected<CreateArguments, ir::Failure> values =
        fixed_arguments(spec, arguments);
    if (!values) return std::unexpected(std::move(values.error()));
    if (std::optional<std::string> error =
            invalid_fixed_values(spec, *values)) {
        return std::unexpected(ir::Failure{
            "svg-editor.basic", "parse", std::move(*error)});
    }
    CreationPlan plan = base_plan(spec, *values);
    append_lengths(spec, *values, plan);
    append_text(spec, *values, plan);
    append_paint(spec, *values, plan);
    return plan;
}

std::expected<CreationPlan, ir::Failure> polygon_plan(
    std::span<const std::string> arguments) {
    std::expected<CreateArguments, ir::Failure> values =
        polygon_arguments(arguments);
    if (!values) return std::unexpected(std::move(values.error()));
    std::optional<std::vector<Shape::Point>> points =
        polygon_points(values->values);
    if (!points) {
        return std::unexpected(ir::Failure{
            "svg-editor.basic", "parse",
            "a polygon needs at least three coordinate pairs"});
    }
    CreationPlan plan = base_plan(polygon_type, *values);
    plan.operations.emplace_back(
        ir::WriteProperty{{plan.id, "points"}, std::move(*points)});
    append_paint(polygon_type, *values, plan);
    return plan;
}

std::optional<ir::Entity> shown_entity(const ir::Result& result) {
    const auto* view = std::get_if<ir::View>(&result.result);
    if (view == nullptr) return std::nullopt;
    const auto* node = std::get_if<ir::NodeView>(view);
    return node == nullptr ? std::nullopt
                           : std::optional<ir::Entity>{node->entity};
}

std::string created_in(ir::Flow& flow, const ir::EntityRef& parent,
                       std::string fallback) {
    const ir::Result shown = flow.execute(ir::Show{parent});
    const std::optional<ir::Entity> entity = shown_entity(shown);
    if (!entity) return fallback;
    return entity->display_name + "#" + entity->id;
}

interpreter::CommandResult run_plan(const TypeSpec& spec,
                                    const CreationPlan& plan,
                                    ir::Flow& flow) {
    if (std::optional<ir::Result> failed =
            execute_sequence(flow, plan.operations)) {
        return std::move(*failed);
    }
    std::string summary =
        std::string{spec.display_name} + "#" + plan.id + " created";
    if (plan.parent_named) {
        summary += " in " + created_in(flow, plan.parent, plan.parent.id);
    }
    return success(std::move(summary));
}

interpreter::CommandResult create_fixed(
    const TypeSpec& spec, interpreter::ParsedCommandView command,
    ir::Flow& flow) {
    std::expected<CreationPlan, ir::Failure> plan =
        fixed_plan(spec, values_after_phrase(command));
    if (!plan) return ir::Result{ir::ResultKind::Change, plan.error()};
    return run_plan(spec, *plan, flow);
}

interpreter::CommandResult create_polygon_plan(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    std::expected<CreationPlan, ir::Failure> plan =
        polygon_plan(values_after_phrase(command));
    if (!plan) return ir::Result{ir::ResultKind::Change, plan.error()};
    return run_plan(polygon_type, *plan, flow);
}

}  // namespace

interpreter::CommandResult create_rect(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_fixed(rect_type, command, flow);
}

interpreter::CommandResult create_circle(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_fixed(circle_type, command, flow);
}

interpreter::CommandResult create_ellipse(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_fixed(ellipse_type, command, flow);
}

interpreter::CommandResult create_line(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_fixed(line_type, command, flow);
}

interpreter::CommandResult create_polygon(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_polygon_plan(command, flow);
}

interpreter::CommandResult create_text(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_fixed(text_type, command, flow);
}

interpreter::CommandResult create_group(
    interpreter::ParsedCommandView command, ir::Flow& flow) {
    return create_fixed(group_type, command, flow);
}

}  // namespace svg_editor::basic_plugin
