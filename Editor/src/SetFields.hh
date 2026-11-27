#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "Exhaustive.hh"
#include "Naming.hh"
#include "Outcome.hh"
#include "SetSupport.hh"

namespace svg_editor::editor_set {

struct NoCheck {};
struct FiniteCheck {};
struct NonnegativeCheck {};
struct CanvasCheck {};
struct OpacityCheck {};
struct ViewBoxCheck {};
struct TransformCheck {};

template<typename Owner>
struct OwnerAccess;

template<>
struct OwnerAccess<IdentityAttr> {
    static IdentityAttr* get(SVGNode& element) {
        return &element.identity_attr;
    }
};

template<>
struct OwnerAccess<PaintAttr> {
    static PaintAttr* get(SVGNode& element) {
        return &element.paint_attr;
    }
};

template<>
struct OwnerAccess<TransformAttr> {
    static TransformAttr* get(SVGNode& element) {
        return &element.transform_attr;
    }
};

template<>
struct OwnerAccess<Shape::Rect> {
    static Shape::Rect* get(SVGNode& element) {
        Shape* shape = std::get_if<Shape>(&element.data);
        if (shape == nullptr) return nullptr;
        return std::get_if<Shape::Rect>(&shape->specific);
    }
};

template<>
struct OwnerAccess<Shape::Circle> {
    static Shape::Circle* get(SVGNode& element) {
        Shape* shape = std::get_if<Shape>(&element.data);
        if (shape == nullptr) return nullptr;
        return std::get_if<Shape::Circle>(&shape->specific);
    }
};

template<>
struct OwnerAccess<Shape::Ellipse> {
    static Shape::Ellipse* get(SVGNode& element) {
        Shape* shape = std::get_if<Shape>(&element.data);
        if (shape == nullptr) return nullptr;
        return std::get_if<Shape::Ellipse>(&shape->specific);
    }
};

template<>
struct OwnerAccess<Shape::Line> {
    static Shape::Line* get(SVGNode& element) {
        Shape* shape = std::get_if<Shape>(&element.data);
        if (shape == nullptr) return nullptr;
        return std::get_if<Shape::Line>(&shape->specific);
    }
};

template<>
struct OwnerAccess<Shape::Polygon> {
    static Shape::Polygon* get(SVGNode& element) {
        Shape* shape = std::get_if<Shape>(&element.data);
        if (shape == nullptr) return nullptr;
        return std::get_if<Shape::Polygon>(&shape->specific);
    }
};

template<>
struct OwnerAccess<Container::SVG> {
    static Container::SVG* get(SVGNode& element) {
        Container* container = std::get_if<Container>(&element.data);
        if (container == nullptr) return nullptr;
        return std::get_if<Container::SVG>(&container->specific);
    }
};

template<>
struct OwnerAccess<Container::Group> {
    static Container::Group* get(SVGNode& element) {
        Container* container = std::get_if<Container>(&element.data);
        if (container == nullptr) return nullptr;
        return std::get_if<Container::Group>(&container->specific);
    }
};

template<>
struct OwnerAccess<Text::Common> {
    static Text::Common* get(SVGNode& element) {
        Text* text = std::get_if<Text>(&element.data);
        return text == nullptr ? nullptr : &text->common;
    }
};

template<>
struct OwnerAccess<Text::Path> {
    static Text::Path* get(SVGNode& element) {
        Text* text = std::get_if<Text>(&element.data);
        if (text == nullptr) return nullptr;
        return std::get_if<Text::Path>(&text->specific);
    }
};

template<typename Member, typename Value>
Member stored_value_as(const Value& value) {
    static_assert(std::same_as<Member, Value>,
                  "member storage needs an explicit conversion");
    return value;
}

template<>
inline MaybeLengthPercentage stored_value_as<MaybeLengthPercentage,
                                            LengthPercentage>(
    const LengthPercentage& value) {
    return maybe_length_percentage(value);
}

template<>
inline std::optional<Paint> stored_value_as<std::optional<Paint>, Paint>(
    const Paint& value) {
    return value;
}

template<>
inline std::optional<float> stored_value_as<std::optional<float>, float>(
    const float& value) {
    return value;
}

template<>
inline std::optional<Container::ViewBox>
stored_value_as<std::optional<Container::ViewBox>, Container::ViewBox>(
    const Container::ViewBox& value) {
    return value;
}

template<>
inline std::optional<Text::Anchor>
stored_value_as<std::optional<Text::Anchor>, Text::Anchor>(
    const Text::Anchor& value) {
    return value;
}

template<typename Check, typename Value>
std::optional<Refusal> check_value(std::string_view, const Value&) {
    return std::nullopt;
}

template<>
inline std::optional<Refusal> check_value<FiniteCheck>(
    std::string_view name, const LengthPercentage& value) {
    return finite_value(name, value);
}

template<>
inline std::optional<Refusal> check_value<NonnegativeCheck>(
    std::string_view name, const LengthPercentage& value) {
    return nonnegative(name, value);
}

template<>
inline std::optional<Refusal> check_value<CanvasCheck>(
    std::string_view name, const LengthPercentage& value) {
    if (std::optional<Refusal> problem = finite_value(name, value)) return problem;
    if (numeric_value(value) <= 0.0F) {
        return fault::NonPositiveCanvas{std::string{name}};
    }
    return std::nullopt;
}

template<>
inline std::optional<Refusal> check_value<OpacityCheck>(
    std::string_view, const float& value) {
    return opacity_problem(value);
}

template<>
inline std::optional<Refusal> check_value<ViewBoxCheck>(
    std::string_view, const Container::ViewBox& value) {
    return view_box_problem(value);
}

template<>
inline std::optional<Refusal> check_value<TransformCheck>(
    std::string_view name, const Transform& value) {
    if (is_finite(value)) return std::nullopt;
    return fault::NonFiniteValue{std::string{name}};
}

template<typename Owner, typename Member, typename Value, typename Check>
struct MemberField {
    Member Owner::* member;
};

template<typename Owner, typename Member, typename Value, typename Check>
bool bind_member(const MemberField<Owner, Member, Value, Check>& field,
                 SVGNode& element, const Value& value,
                 std::string_view name, std::optional<Refusal>& problem) {
    Owner* owner = OwnerAccess<Owner>::get(element);
    if (owner == nullptr) return false;
    problem = check_value<Check>(name, value);
    if (!problem) owner->*field.member = stored_value_as<Member>(value);
    return true;
}

template<typename Owner, typename Member, typename Value, typename Check>
void try_bind(const MemberField<Owner, Member, Value, Check>& field,
              SVGNode& element, const Value& value, std::string_view name,
              bool& matched, std::optional<Refusal>& problem) {
    if (matched) return;
    matched = bind_member(field, element, value, name, problem);
}

template<typename Field>
std::expected<SVGNode*, Refusal> element_payload(
    std::optional<Node>& payload) {
    if (!payload) return std::unexpected(Refusal{fault::InternalError{}});
    SVGNode* element = std::get_if<SVGNode>(&*payload);
    if (element == nullptr) {
        return std::unexpected(
            Refusal{fault::UnknownAttribute{std::string{Set<Field>::name}}});
    }
    return element;
}

template<typename Field>
Outcome commit_attribute(Transaction& document, Id node,
                         const Set<Field>& intent,
                         std::optional<Node>& payload,
                         std::optional<Refusal>& problem) {
    if (problem) return refused(Kind::Change, std::move(*problem));
    const event::NodeName node_name = name_of(document, node);
    document.update(node, std::move(*payload));
    return happened(
        Kind::Change,
        event::AttributeSet{node_name, std::string{Set<Field>::name},
                            attribute_value_text(intent.value)});
}

template<typename Field, typename... Fields>
Outcome apply_member_fields(Transaction& document, Id node,
                            const Set<Field>& intent,
                            const std::tuple<Fields...>& fields) {
    std::optional<Node> payload = document.node(node);
    const std::expected<SVGNode*, Refusal> element =
        element_payload<Field>(payload);
    if (!element) return refused(Kind::Change, element.error());
    bool matched = false;
    std::optional<Refusal> problem;
    std::apply(
        [&](const auto&... field) {
            (try_bind(field, **element, intent.value, Set<Field>::name, matched,
                      problem),
             ...);
        },
        fields);
    if (!matched) {
        return refused(Kind::Change,
                       fault::UnknownAttribute{std::string{Set<Field>::name}});
    }
    return commit_attribute(document, node, intent, payload, problem);
}

template<typename Field>
struct FieldEdit {
    static Outcome apply(Transaction&, Id, const Set<Field>&) {
        static_assert(always_false<Field>,
                      "no Editor binding exists for this Set field");
        return refused(Kind::Change, fault::InternalError{});
    }
};

template<typename Field, typename... Fields>
Outcome apply_fields(Transaction& document, Id node, const Set<Field>& intent,
                     const Fields&... fields) {
    return apply_member_fields(document, node, intent,
                               std::tuple<Fields...>{fields...});
}

}  // namespace svg_editor::editor_set
