#include "SvgReaderInternal.hh"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace svg_reader_detail {

void SvgReader::require_nonnegative(const XmlNode& node,
                                    std::string_view name,
                                    LengthPercentage value) const {
    const float number = std::holds_alternative<Length>(value)
                             ? std::get<Length>(value).value
                             : std::get<Percentage>(value).value;
    if (number < 0.0F) {
        fail(SvgProblem::InvalidAttributeValue, node, std::string{name},
             to_text(value), "nonnegative");
    }
}

template<typename Value>
Value read_attribute_value(const SvgReader&, const XmlNode&,
                           const XmlAttribute&, bool) {
    static_assert(always_false<Value>,
                  "no SVG reader for this attribute value type");
    return Value{};
}

template<>
std::string read_attribute_value<std::string>(
    const SvgReader&, const XmlNode&, const XmlAttribute& attribute, bool) {
    return attribute.value;
}

template<>
LengthPercentage read_attribute_value<LengthPercentage>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool nonnegative) {
    const std::optional<LengthPercentage> value =
        SvgValueReader::length(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "length");
    }
    if (nonnegative) {
        reader.require_nonnegative(node, attribute.name, *value);
    }
    return *value;
}

template<>
MaybeLengthPercentage read_attribute_value<MaybeLengthPercentage>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool nonnegative) {
    return maybe_length_percentage(read_attribute_value<LengthPercentage>(
        reader, node, attribute, nonnegative));
}

template<>
std::vector<Shape::Point> read_attribute_value<std::vector<Shape::Point>>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool) {
    const std::optional<std::vector<Shape::Point>> value =
        SvgValueReader::points(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "points");
    }
    return *value;
}

template<>
std::optional<Paint> read_attribute_value<std::optional<Paint>>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool) {
    const std::optional<Paint> value =
        SvgValueReader::paint(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "paint");
    }
    return value;
}

template<>
std::optional<Text::Anchor> read_attribute_value<std::optional<Text::Anchor>>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool) {
    const std::optional<Text::Anchor> value =
        SvgValueReader::text_anchor(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "text-anchor");
    }
    return value;
}

template<>
std::optional<Container::ViewBox>
read_attribute_value<std::optional<Container::ViewBox>>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool) {
    const std::optional<Container::ViewBox> value =
        SvgValueReader::view_box(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "viewBox");
    }
    return value;
}

template<>
std::optional<float> read_attribute_value<std::optional<float>>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool) {
    const std::optional<float> value =
        SvgValueReader::opacity(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "opacity");
    }
    return value;
}

template<>
Transform read_attribute_value<Transform>(
    const SvgReader& reader, const XmlNode& node,
    const XmlAttribute& attribute, bool) {
    const std::optional<Transform> value =
        SvgValueReader::transform(attribute.value);
    if (!value) {
        reader.fail(SvgProblem::InvalidAttributeValue, node, attribute.name,
                    attribute.value, "transform");
    }
    return *value;
}

}  // namespace svg_reader_detail
