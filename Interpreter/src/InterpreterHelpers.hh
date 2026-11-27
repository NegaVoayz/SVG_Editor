#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Event.hh"
#include "Intent.hh"
#include "Ir.hh"
#include "Operation.hh"
#include "OperationTranslation.hh"
#include "Planner.hh"
#include "Presentation.hh"

namespace svg_editor::interpreter::support {

inline std::string quote_if_needed(std::string_view text) {
    return detail::quote_if_needed(text);
}

inline std::string_view operation_name(ir::OperationKind kind) {
    return detail::operation_name(kind);
}

inline std::string text_of(const Planner& planner, Id node) {
    std::string text;
    for (const Id child : planner.children(node)) {
        const std::optional<Node> payload = planner.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            text += std::get<PlainText>(*payload).content;
        }
    }
    return text;
}

inline std::vector<NodeRef> all_refs(const Intent& intent) {
    return detail::all_refs(intent);
}

inline void add_length(std::vector<ir::Property>& properties, std::string name,
                       LengthPercentage value) {
    properties.push_back(ir::Property{std::move(name), value});
}

inline void add_paint(std::vector<ir::Property>& properties, std::string name,
                      const std::optional<Paint>& value) {
    if (value) properties.push_back(ir::Property{std::move(name), *value});
}

struct ShapeProperties {
    std::vector<ir::Property>& properties;

    void operator()(const Shape::Rect& value) const {
        add_length(properties, "x", value.x);
        add_length(properties, "y", value.y);
        add_length(properties, "w", value.w);
        add_length(properties, "h", value.h);
    }
    void operator()(const Shape::Circle& value) const {
        add_length(properties, "cx", value.cx);
        add_length(properties, "cy", value.cy);
        add_length(properties, "r", value.r);
    }
    void operator()(const Shape::Ellipse& value) const {
        add_length(properties, "cx", value.cx);
        add_length(properties, "cy", value.cy);
        add_length(properties, "rx", value.rx);
        add_length(properties, "ry", value.ry);
    }
    void operator()(const Shape::Line& value) const {
        add_length(properties, "x1", value.x1);
        add_length(properties, "y1", value.y1);
        add_length(properties, "x2", value.x2);
        add_length(properties, "y2", value.y2);
    }
    void operator()(const Shape::Polygon& value) const {
        properties.push_back(ir::Property{"points", value.points});
    }
};

struct TargetReference {
    std::optional<ir::EntityRef> operator()(const ir::CreateNode& value) const {
        return value.parent;
    }
    std::optional<ir::EntityRef> operator()(const ir::Delete& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::Move& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::ScaleBy& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::Group&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Ungroup& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::AddTo& value) const {
        return value.parent;
    }
    std::optional<ir::EntityRef> operator()(const ir::Front& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::Back& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::SetProperty& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::ReadProperty&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::WriteProperty&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Undo&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Redo&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Checkout&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::SetCanvas&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Init&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Show& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(
        const ir::ShowChildren& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::ShowHistory&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Read&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::Save&) const {
        return std::nullopt;
    }
    std::optional<ir::EntityRef> operator()(const ir::HasChanged& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::Brief& value) const {
        return value.node;
    }
    std::optional<ir::EntityRef> operator()(const ir::ListDirectory&) const {
        return std::nullopt;
    }
};

inline std::optional<event::EditEvent> edit_event_of(const Event& event) {
    return detail::edit_event_of(event);
}

inline std::string edit_event_summary(const event::EditEvent& event) {
    return detail::edit_event_summary(event);
}

inline std::string refusal_message(const Refusal& refusal) {
    return detail::refusal_message(refusal);
}

inline std::string refusal_plugin(const Refusal& refusal) {
    return detail::refusal_plugin(refusal);
}

inline std::string event_summary(const Event& event) {
    return detail::event_summary(event);
}

}  // namespace svg_editor::interpreter::support
