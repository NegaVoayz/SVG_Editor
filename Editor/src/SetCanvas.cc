#include "SetShared.hh"

#include <utility>

namespace svg_editor::editor_set {

namespace {

template<typename Visitor>
bool visit_canvas(SVGNode& element, Visitor visitor) {
    if (!std::holds_alternative<Container>(element.data)) return false;
    return std::visit(visitor, std::get<Container>(element.data).specific);
}

struct WidthVisitor {
    MaybeLengthPercentage value;
    bool operator()(Container::Group&) const { return false; }
    bool operator()(Container::Defs&) const { return false; }
    bool operator()(Container::SVG& canvas) const {
        canvas.width = value;
        return true;
    }
    bool operator()(Container::Symbol&) const { return false; }
    bool operator()(Container::Switch&) const { return false; }
};

struct HeightVisitor {
    MaybeLengthPercentage value;
    bool operator()(Container::Group&) const { return false; }
    bool operator()(Container::Defs&) const { return false; }
    bool operator()(Container::SVG& canvas) const {
        canvas.height = value;
        return true;
    }
    bool operator()(Container::Symbol&) const { return false; }
    bool operator()(Container::Switch&) const { return false; }
};

struct XmlnsVisitor {
    const std::string& value;
    bool operator()(Container::Group&) const { return false; }
    bool operator()(Container::Defs&) const { return false; }
    bool operator()(Container::SVG& canvas) const {
        canvas.xmlns = value;
        return true;
    }
    bool operator()(Container::Symbol&) const { return false; }
    bool operator()(Container::Switch&) const { return false; }
};

struct ViewBoxVisitor {
    const Container::ViewBox& value;
    bool operator()(Container::Group&) const { return false; }
    bool operator()(Container::Defs&) const { return false; }
    bool operator()(Container::SVG& canvas) const {
        canvas.view_box = value;
        return true;
    }
    bool operator()(Container::Symbol&) const { return false; }
    bool operator()(Container::Switch&) const { return false; }
};

}  // namespace

bool assign_canvas_width(SVGNode& element, MaybeLengthPercentage value) {
    return visit_canvas(element, WidthVisitor{std::move(value)});
}

bool assign_canvas_height(SVGNode& element, MaybeLengthPercentage value) {
    return visit_canvas(element, HeightVisitor{std::move(value)});
}

Outcome apply(Transaction& document, Id node, const SetStrokeWidth& intent) {
    if (std::optional<Refusal> problem =
            stroke_width_problem(document, node, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [value = intent.value](
                                                     SVGNode& element) {
        element.paint_attr.stroke_width = maybe_length_percentage(value);
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetWidth& intent) {
    if (std::optional<Refusal> problem =
            canvas_or_rect_dimension(document, node, SetWidth::name,
                                     intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [value = intent.value](
                                                     SVGNode& element) {
        if (assign_canvas_width(element, maybe_length_percentage(value))) {
            return true;
        }
        return on_shape(element, [value](Shape& shape) {
            return assign_w(shape, value);
        });
    });
}

Outcome apply(Transaction& document, Id node, const SetHeight& intent) {
    if (std::optional<Refusal> problem =
            canvas_or_rect_dimension(document, node, SetHeight::name,
                                     intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [value = intent.value](
                                                     SVGNode& element) {
        if (assign_canvas_height(element, maybe_length_percentage(value))) {
            return true;
        }
        return on_shape(element, [value](Shape& shape) {
            return assign_h(shape, value);
        });
    });
}

Outcome apply(Transaction& document, Id node, const SetStartOffset& intent) {
    if (std::optional<Refusal> problem =
            finite_value(SetStartOffset::name, intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [value = intent.value](
                                                     SVGNode& element) {
        if (!std::holds_alternative<Text>(element.data)) return false;
        Text& text = std::get<Text>(element.data);
        if (!std::holds_alternative<Text::Path>(text.specific)) return false;
        std::get<Text::Path>(text.specific).startOffset =
            maybe_length_percentage(value);
        return true;
    });
}

Outcome apply(Transaction& document, Id node, const SetXmlns& intent) {
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        return visit_canvas(element, XmlnsVisitor{intent.value});
    });
}

Outcome apply(Transaction& document, Id node, const SetViewBox& intent) {
    if (std::optional<Refusal> problem = view_box_problem(intent.value)) {
        return refused(Kind::Change, std::move(*problem));
    }
    return set_element(document, node, intent, [&intent](SVGNode& element) {
        return visit_canvas(element, ViewBoxVisitor{intent.value});
    });
}

}  // namespace svg_editor::editor_set
