#pragma once

#include "SetFields.hh"

namespace svg_editor::editor_set {

template<>
struct FieldEdit<edit_field::Dx> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Dx>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Text::Common, MaybeLengthPercentage, LengthPercentage,
                        FiniteCheck>{&Text::Common::dx});
    }
};

template<>
struct FieldEdit<edit_field::Dy> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Dy>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Text::Common, MaybeLengthPercentage, LengthPercentage,
                        FiniteCheck>{&Text::Common::dy});
    }
};

template<>
struct FieldEdit<edit_field::StrokeWidth> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::StrokeWidth>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<PaintAttr, MaybeLengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&PaintAttr::stroke_width});
    }
};

template<>
struct FieldEdit<edit_field::Width> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Width>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Container::SVG, MaybeLengthPercentage, LengthPercentage,
                        CanvasCheck>{&Container::SVG::width},
            MemberField<Shape::Rect, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Rect::w});
    }
};

template<>
struct FieldEdit<edit_field::Height> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Height>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Container::SVG, MaybeLengthPercentage, LengthPercentage,
                        CanvasCheck>{&Container::SVG::height},
            MemberField<Shape::Rect, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Rect::h});
    }
};

template<>
struct FieldEdit<edit_field::StartOffset> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::StartOffset>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Text::Path, MaybeLengthPercentage, LengthPercentage,
                        FiniteCheck>{&Text::Path::startOffset});
    }
};

template<>
struct FieldEdit<edit_field::FontSize> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::FontSize>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Text::Common, MaybeLengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Text::Common::font_size});
    }
};

}  // namespace svg_editor::editor_set
