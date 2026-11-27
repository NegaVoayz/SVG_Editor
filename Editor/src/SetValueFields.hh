#pragma once

#include "SetFields.hh"

namespace svg_editor::editor_set {

template<>
struct FieldEdit<edit_field::Class> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Class>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<IdentityAttr, std::string, std::string, NoCheck>{
                &IdentityAttr::class_});
    }
};

template<>
struct FieldEdit<edit_field::Xmlns> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Xmlns>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Container::SVG, std::string, std::string, NoCheck>{
                &Container::SVG::xmlns});
    }
};

template<>
struct FieldEdit<edit_field::Href> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Href>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Text::Path, std::string, std::string, NoCheck>{
                &Text::Path::href});
    }
};

template<>
struct FieldEdit<edit_field::Text> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Text>& intent) {
        return set_text(document, node, intent.value, Set<edit_field::Text>::name);
    }
};

template<>
struct FieldEdit<edit_field::Content> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Content>& intent) {
        return set_text(document, node, intent.value,
                        Set<edit_field::Content>::name);
    }
};

template<>
struct FieldEdit<edit_field::Fill> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Fill>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<PaintAttr, std::optional<Paint>, Paint, NoCheck>{
                &PaintAttr::fill});
    }
};

template<>
struct FieldEdit<edit_field::Stroke> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Stroke>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<PaintAttr, std::optional<Paint>, Paint, NoCheck>{
                &PaintAttr::stroke});
    }
};

template<>
struct FieldEdit<edit_field::ViewBox> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::ViewBox>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Container::SVG, std::optional<Container::ViewBox>,
                        Container::ViewBox, ViewBoxCheck>{
                &Container::SVG::view_box});
    }
};

template<>
struct FieldEdit<edit_field::TextAnchor> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::TextAnchor>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Text::Common, std::optional<Text::Anchor>, Text::Anchor,
                        NoCheck>{&Text::Common::text_anchor});
    }
};

template<>
struct FieldEdit<edit_field::Opacity> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Opacity>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<PaintAttr, std::optional<float>, float, OpacityCheck>{
                &PaintAttr::opacity});
    }
};

template<>
struct FieldEdit<edit_field::Transform> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Transform>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<TransformAttr, Transform, Transform, TransformCheck>{
                &TransformAttr::transform});
    }
};

template<>
struct FieldEdit<edit_field::Points> {
    static Outcome apply(Transaction& document, Id node,
                         const Set<edit_field::Points>& intent) {
        return apply_fields(
            document, node, intent,
            MemberField<Shape::Polygon, std::vector<Shape::Point>,
                        std::vector<Shape::Point>, NoCheck>{
                &Shape::Polygon::points});
    }
};

}  // namespace svg_editor::editor_set
