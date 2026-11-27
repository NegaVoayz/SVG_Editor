#pragma once

#include "SetFields.hh"

namespace svg_editor::editor_set {

template<>
struct FieldEdit<edit_field::X> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::X>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Rect, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Rect::x},
            MemberField<Text::Common, MaybeLengthPercentage, LengthPercentage,
                        FiniteCheck>{&Text::Common::x});
    }
};

template<>
struct FieldEdit<edit_field::Y> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Y>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Rect, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Rect::y},
            MemberField<Text::Common, MaybeLengthPercentage, LengthPercentage,
                        FiniteCheck>{&Text::Common::y});
    }
};

template<>
struct FieldEdit<edit_field::W> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::W>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Rect, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Rect::w});
    }
};

template<>
struct FieldEdit<edit_field::H> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::H>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Rect, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Rect::h});
    }
};

template<>
struct FieldEdit<edit_field::Cx> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Cx>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Circle, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Circle::cx},
            MemberField<Shape::Ellipse, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Ellipse::cx});
    }
};

template<>
struct FieldEdit<edit_field::Cy> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Cy>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Circle, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Circle::cy},
            MemberField<Shape::Ellipse, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Ellipse::cy});
    }
};

template<>
struct FieldEdit<edit_field::R> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::R>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Circle, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Circle::r});
    }
};

template<>
struct FieldEdit<edit_field::Rx> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Rx>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Ellipse, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Ellipse::rx});
    }
};

template<>
struct FieldEdit<edit_field::Ry> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Ry>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Ellipse, LengthPercentage, LengthPercentage,
                        NonnegativeCheck>{&Shape::Ellipse::ry});
    }
};

template<>
struct FieldEdit<edit_field::X1> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::X1>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Line, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Line::x1});
    }
};

template<>
struct FieldEdit<edit_field::Y1> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Y1>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Line, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Line::y1});
    }
};

template<>
struct FieldEdit<edit_field::X2> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::X2>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Line, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Line::x2});
    }
};

template<>
struct FieldEdit<edit_field::Y2> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Y2>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Line, LengthPercentage, LengthPercentage,
                        FiniteCheck>{&Shape::Line::y2});
    }
};

}  // namespace svg_editor::editor_set
