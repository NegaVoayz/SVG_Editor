#include "SvgReaderInternal.hh"

namespace svg_reader_detail {

template<typename T>
Shape::Kinds read_shape_payload(const SvgReader&, const XmlNode&) {
    static_assert(always_false<T>,
                  "no SVG reader for this shape alternative");
    return Shape::Rect{};
}

template<>
Shape::Kinds read_shape_payload<Shape::Rect>(const SvgReader& reader,
                                             const XmlNode& node) {
    const LengthPercentage zero = Length{0.0F, Length::Unit::UserUnit};
    Shape::Rect rect{zero, zero, zero, zero};
    reader.read_fields(node, rect, svg_fields::rect_fields);
    return rect;
}

template<>
Shape::Kinds read_shape_payload<Shape::Circle>(const SvgReader& reader,
                                               const XmlNode& node) {
    const LengthPercentage zero = Length{0.0F, Length::Unit::UserUnit};
    Shape::Circle circle{zero, zero, zero};
    reader.read_fields(node, circle, svg_fields::circle_fields);
    return circle;
}

template<>
Shape::Kinds read_shape_payload<Shape::Ellipse>(const SvgReader& reader,
                                                const XmlNode& node) {
    const LengthPercentage zero = Length{0.0F, Length::Unit::UserUnit};
    Shape::Ellipse ellipse{zero, zero, zero, zero};
    reader.read_fields(node, ellipse, svg_fields::ellipse_fields);
    return ellipse;
}

template<>
Shape::Kinds read_shape_payload<Shape::Line>(const SvgReader& reader,
                                             const XmlNode& node) {
    const LengthPercentage zero = Length{0.0F, Length::Unit::UserUnit};
    Shape::Line line{zero, zero, zero, zero};
    reader.read_fields(node, line, svg_fields::line_fields);
    return line;
}

template<>
Shape::Kinds read_shape_payload<Shape::Polygon>(const SvgReader& reader,
                                                const XmlNode& node) {
    Shape::Polygon polygon;
    reader.read_fields(node, polygon, svg_fields::polygon_fields);
    return polygon;
}

template<typename T>
Text::Kinds read_text_payload(const SvgReader&, const XmlNode&) {
    static_assert(always_false<T>,
                  "no SVG reader for this text alternative");
    return Text::Wrapper{};
}

template<>
Text::Kinds read_text_payload<Text::Wrapper>(const SvgReader&,
                                             const XmlNode&) {
    return Text::Wrapper{};
}

template<>
Text::Kinds read_text_payload<Text::Span>(const SvgReader&,
                                          const XmlNode&) {
    return Text::Span{};
}

template<>
Text::Kinds read_text_payload<Text::Path>(const SvgReader& reader,
                                          const XmlNode& node) {
    Text::Path path;
    reader.read_fields(node, path, svg_fields::text_path_fields);
    return path;
}

template<typename T>
Container::Kinds read_container_payload(const SvgReader&, const XmlNode&) {
    static_assert(always_false<T>,
                  "no SVG reader for this container alternative");
    return Container::Group{};
}

template<>
Container::Kinds read_container_payload<Container::Group>(
    const SvgReader& reader, const XmlNode& node) {
    Container::Group group;
    reader.read_fields(node, group, svg_fields::group_fields);
    return group;
}

template<>
Container::Kinds read_container_payload<Container::Defs>(const SvgReader&,
                                                         const XmlNode&) {
    return Container::Defs{};
}

template<>
Container::Kinds read_container_payload<Container::Symbol>(
    const SvgReader&, const XmlNode&) {
    return Container::Symbol{};
}

template<>
Container::Kinds read_container_payload<Container::Switch>(
    const SvgReader&, const XmlNode&) {
    return Container::Switch{};
}

template<>
Container::Kinds read_container_payload<Container::SVG>(
    const SvgReader& reader, const XmlNode& node) {
    Container::SVG canvas;
    reader.read_fields(node, canvas, svg_fields::svg_fields);
    return canvas;
}

}  // namespace svg_reader_detail
