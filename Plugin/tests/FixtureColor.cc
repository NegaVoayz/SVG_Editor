#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "Plugin.hh"
#include "FixtureColor.hh"

namespace fixture_commands {

using namespace svg_editor;

#if FIXTURE_COMMANDS && !FIXTURE_SECOND && !FIXTURE_DATA && \
    !FIXTURE_LATE_COMMAND_FAILURE

std::optional<ir::Result> submit(ir::Flow& flow, ir::Operation operation) {
    ir::Result result = flow.execute(std::move(operation));
    if (!result.ok()) return result;
    return std::nullopt;
}

std::string paint_word(const Paint& paint) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 3>
        words{{{"red", "red"}, {"green", "green"}, {"blue", "blue"}}};
    const std::string text = to_text(paint);
    for (const auto& [needle, word] : words) {
        if (text.find(needle) != std::string::npos) return std::string{word};
    }
    return "old";
}

std::string color_word(const ir::Value& value) {
    const auto* paint = std::get_if<Paint>(&value);
    if (paint == nullptr) return "old";
    return paint_word(*paint);
}

std::optional<ir::Result> usage_error(plugin::ParsedCommandView command) {
    if (command.arguments().size() == 1) return std::nullopt;
    return ir::Result{
        ir::ResultKind::Unknown,
        ir::Failure{"fixture.test", "usage", "say takes '<id>'"}};
}

const ir::PropertyView* property_view(const ir::Result& result) {
    if (!result.ok()) return nullptr;
    const auto* view = std::get_if<ir::View>(&result.result);
    if (view == nullptr) return nullptr;
    return std::get_if<ir::PropertyView>(view);
}

std::optional<ir::Value> fill_value(const ir::Result& result) {
    const auto* property = property_view(result);
    if (property == nullptr || !property->value) return std::nullopt;
    return *property->value;
}

std::variant<ir::Value, ir::Result> fill_of(ir::Flow& flow,
                                            const std::string& id) {
    const ir::Result read =
        flow.execute(ir::ReadProperty{ir::PropertyRef{id, "fill"}});
    if (!read.ok()) return read;
    const std::optional<ir::Value> value = fill_value(read);
    if (!value) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"fixture.test", "missing-fill",
                        "no fill to describe"}};
    }
    return *value;
}

bool write_text_fields(interpreter::IntentFlow& intents, const NodeRef& text,
                       const std::string& word) {
    if (!intents.execute(Set<edit_field::X>{
            text, Length{0.0F, Length::Unit::UserUnit}}).ok()) {
        return false;
    }
    if (!intents.execute(Set<edit_field::Y>{
            text, Length{0.0F, Length::Unit::UserUnit}}).ok()) {
        return false;
    }
    return intents.execute(Set<edit_field::Content>{text, word}).ok();
}

ir::Result add_color_text(ir::Flow& flow, interpreter::IntentFlow& intents,
                          const std::string& id, const ir::Value& fill) {
    const std::string text_id = id + "-color";
    const std::string word = color_word(fill);
    if (std::optional<ir::Result> failed =
            submit(flow, ir::CreateNode{text_id, "svg:text"})) {
        return std::move(*failed);
    }
    const NodeRef text{SvgIdRef{text_id}};
    if (!write_text_fields(intents, text, word)) {
        return ir::Result{
            ir::ResultKind::Unknown,
            ir::Failure{"fixture.test", "intent-refused",
                        "the backend refused the text fields"}};
    }
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.operation = "say";
    report.summary = "said " + word;
    return ir::Result{report.kind, std::move(report)};
}

plugin::CommandResult say(plugin::ParsedCommandView command, ir::Flow& flow,
                          interpreter::IntentFlow& intents) {
    if (std::optional<ir::Result> error = usage_error(command)) {
        return std::move(*error);
    }
    const std::string id = command.arguments().front();
    const std::variant<ir::Value, ir::Result> fill = fill_of(flow, id);
    if (const auto* error = std::get_if<ir::Result>(&fill)) return *error;
    return add_color_text(flow, intents, id, std::get<ir::Value>(fill));
}

#endif

}  // namespace fixture_commands
