#include "Interpreter.hh"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>

#include "ElementName.hh"
#include "InterpreterHelpers.hh"

namespace svg_editor::interpreter {

using namespace support;

namespace {

void append_present(std::vector<ir::Property>& properties, std::string name,
                    const MaybeLengthPercentage& value) {
    const std::optional<LengthPercentage> present =
        present_length_percentage(value);
    if (present) properties.push_back(ir::Property{std::move(name), *present});
}

void append_text_properties(std::vector<ir::Property>& properties,
                            const Text::Common& common) {
    append_present(properties, "x", common.x);
    append_present(properties, "y", common.y);
    append_present(properties, "dx", common.dx);
    append_present(properties, "dy", common.dy);
    if (common.text_anchor) {
        properties.push_back(
            ir::Property{"text-anchor", *common.text_anchor});
    }
    append_present(properties, "font-size", common.font_size);
}

ir::Entity finish_standard(ir::Entity entity, const SVGNode& element) {
    add_paint(entity.properties, "fill", element.paint_attr.fill);
    add_paint(entity.properties, "stroke", element.paint_attr.stroke);
    append_present(entity.properties, "stroke-width",
                   element.paint_attr.stroke_width);
    if (element.paint_attr.opacity) {
        entity.properties.push_back(
            ir::Property{"opacity",
                         static_cast<double>(*element.paint_attr.opacity)});
    }
    return entity;
}

}  // namespace

ir::Report Interpreter::translate_event(const Event& event) const {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.summary = event_summary(event);
    report.operation = "event";
    if (const auto* checkout = std::get_if<event::CheckedOut>(&event)) {
        report.timeline = translate_history(checkout->timeline);
    }
    return report;
}

ir::HistoryView Interpreter::translate_history(
    const HistoryView& history) const {
    const event::HistoryCursor& cursor = history.cursor.get();
    const event::HistoryEntries& entries = history.entries.get();
    ir::HistoryView result;
    result.baseline = cursor.baseline;
    result.head = cursor.head;
    result.position = cursor.position;
    result.depth = cursor.depth;
    result.limit = history.limit;
    result.entries.reserve(entries.size());
    for (const event::HistoryEntry& entry : entries) {
        result.entries.push_back(ir::HistoryEntryView{
            entry.position, entry.commit, edit_event_summary(entry.outcome)});
    }
    return result;
}

ir::Failure Interpreter::translate_refusal(const Refusal& refusal,
                                           ResultKind kind) const {
    return ir::Failure{kind, refusal_plugin(refusal),
                       std::string{detail::refusal_code(refusal)},
                       refusal_message(refusal)};
}

ir::Entity Interpreter::standard_projection(Id node) {
    const std::optional<Node> payload = planner_.node(node);
    if (!payload) return {};
    return standard_projection(node, *payload);
}

ir::Entity Interpreter::standard_projection(Id node, const Node& payload) {
    if (!std::holds_alternative<SVGNode>(payload)) {
        ir::Entity entity;
        entity.type = "svg:text-node";
        entity.display_name = "text-node";
        entity.text = std::get<PlainText>(payload).content;
        return entity;
    }

    const SVGNode& element = std::get<SVGNode>(payload);
    ir::Entity entity;
    entity.id = element.identity_attr.id;
    entity.transform = planner_.transform(node);
    entity.text = text_of(planner_, node);
    if (!element.identity_attr.class_.empty()) {
        entity.properties.push_back(
            ir::Property{"class", element.identity_attr.class_});
    }

    if (std::holds_alternative<Shape>(element.data)) {
        const Shape& shape = std::get<Shape>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); },
            shape.specific)};
        entity.type = "svg:" + entity.display_name;
        std::visit(ShapeProperties{entity.properties}, shape.specific);
    } else if (std::holds_alternative<Container>(element.data)) {
        const Container& container = std::get<Container>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); },
            container.specific)};
        entity.type = "svg:" + entity.display_name;
        if (!std::holds_alternative<Container::SVG>(container.specific)) {
            return finish_standard(entity, element);
        }
        const Container::SVG& canvas =
            std::get<Container::SVG>(container.specific);
        if (!canvas.xmlns.empty() &&
            canvas.xmlns != Container::SVG::default_xmlns) {
            entity.properties.push_back(ir::Property{"xmlns", canvas.xmlns});
        }
        if (const auto width = present_length_percentage(canvas.width)) {
            entity.properties.push_back(ir::Property{"width", *width});
        }
        if (const auto height = present_length_percentage(canvas.height)) {
            entity.properties.push_back(ir::Property{"height", *height});
        }
        if (canvas.view_box) {
            entity.properties.push_back(
                ir::Property{"viewBox", *canvas.view_box});
        }
    } else {
        const Text& text = std::get<Text>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); },
            text.specific)};
        entity.type = "svg:" + entity.display_name;
        append_text_properties(entity.properties, text.common);
    }
    return finish_standard(entity, element);
}

std::optional<ir::Value> Interpreter::standard_property(
    Id node, std::string_view name) {
    if (name == "transform") return standard_projection(node).transform;
    if (name == "text" || name == "content") {
        return standard_projection(node).text;
    }
    const ir::Entity entity = standard_projection(node);
    std::unordered_map<std::string_view, const ir::Value*> properties;
    properties.reserve(entity.properties.size());
    for (const ir::Property& property : entity.properties) {
        properties.try_emplace(property.name, &property.value);
    }
    const auto property = properties.find(name);
    if (property == properties.end()) return std::nullopt;
    return *property->second;
}

}  // namespace svg_editor::interpreter
