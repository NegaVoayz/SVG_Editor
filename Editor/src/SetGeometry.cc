#include "SetShared.hh"

#include <utility>

namespace svg_editor::editor_set {

namespace {

template<typename Attribute>
Outcome finite_shape(Transaction& document, Id node, const Attribute& intent,
                     bool (*assign)(Shape&, const LengthPercentage&)) {
    if (std::optional<Refusal> problem =
            finite_value(Attribute::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_shape(document, node, intent, [assign, &intent](Shape& shape) {
        return assign(shape, intent.value);
    });
}

template<typename Attribute>
Outcome dimension_shape(Transaction& document, Id node,
                        const Attribute& intent, Dimension dimension,
                        bool (*assign)(Shape&, const LengthPercentage&)) {
    if (std::optional<Refusal> problem =
            dimension_if_present(document, node, Attribute::name, intent.value,
                                 dimension)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_shape(document, node, intent, [assign, &intent](Shape& shape) {
        return assign(shape, intent.value);
    });
}

}  // namespace

Outcome apply(Transaction& document, Id node, const SetX& intent) {
    if (std::optional<Refusal> problem = finite_value(SetX::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [value = intent.value](
                                                     SVGNode& element) {
        if (std::holds_alternative<Text>(element.data)) {
            std::get<Text>(element.data).common.x =
                maybe_length_percentage(value);
            return true;
        }
        return on_shape(element, [value](Shape& shape) {
            return assign_x(shape, value);
        });
    });
}

Outcome apply(Transaction& document, Id node, const SetY& intent) {
    if (std::optional<Refusal> problem = finite_value(SetY::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [value = intent.value](
                                                     SVGNode& element) {
        if (std::holds_alternative<Text>(element.data)) {
            std::get<Text>(element.data).common.y =
                maybe_length_percentage(value);
            return true;
        }
        return on_shape(element, [value](Shape& shape) {
            return assign_y(shape, value);
        });
    });
}

Outcome apply(Transaction& document, Id node, const SetW& intent) {
    return dimension_shape(document, node, intent, Dimension::W, assign_w);
}

Outcome apply(Transaction& document, Id node, const SetH& intent) {
    return dimension_shape(document, node, intent, Dimension::H, assign_h);
}

Outcome apply(Transaction& document, Id node, const SetCx& intent) {
    return finite_shape(document, node, intent, assign_cx);
}

Outcome apply(Transaction& document, Id node, const SetCy& intent) {
    return finite_shape(document, node, intent, assign_cy);
}

Outcome apply(Transaction& document, Id node, const SetR& intent) {
    return dimension_shape(document, node, intent, Dimension::R, assign_r);
}

Outcome apply(Transaction& document, Id node, const SetRx& intent) {
    return dimension_shape(document, node, intent, Dimension::Rx, assign_rx);
}

Outcome apply(Transaction& document, Id node, const SetRy& intent) {
    return dimension_shape(document, node, intent, Dimension::Ry, assign_ry);
}

Outcome apply(Transaction& document, Id node, const SetX1& intent) {
    return finite_shape(document, node, intent, assign_x1);
}

Outcome apply(Transaction& document, Id node, const SetY1& intent) {
    return finite_shape(document, node, intent, assign_y1);
}

Outcome apply(Transaction& document, Id node, const SetX2& intent) {
    return finite_shape(document, node, intent, assign_x2);
}

Outcome apply(Transaction& document, Id node, const SetY2& intent) {
    return finite_shape(document, node, intent, assign_y2);
}

Outcome apply(Transaction& document, Id node, const SetPoints& intent) {
    return set_shape(document, node, intent, [&intent](Shape& shape) {
        return assign_points(shape, intent.value);
    });
}

}  // namespace svg_editor::editor_set
