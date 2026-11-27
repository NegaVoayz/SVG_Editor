#include "svg_io_test_shared.hh"

namespace svg_io_test {

namespace {

void check_schema_tables() {
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::common_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::svg_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::group_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::rect_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::circle_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::ellipse_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::line_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::polygon_fields));
    CHECK(svg_fields::has_unique_attribute_names(svg_fields::text_common_fields));
    CHECK(svg_fields::has_unique_attribute_names(
        svg_fields::text_path_attributes));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::svg_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::group_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::rect_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::circle_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::ellipse_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::line_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::polygon_fields));
    CHECK(svg_fields::disjoint_attribute_names(svg_fields::common_fields,
                                               svg_fields::text_common_fields));
    CHECK(svg_fields::disjoint_attribute_names(
        svg_fields::common_fields, svg_fields::text_path_attributes));
    CHECK(svg_schema::is_element("rect"));
    CHECK(svg_schema::is_element("polygon"));
    CHECK(svg_schema::is_element("switch"));
    CHECK(svg_schema::is_element("textPath"));
    CHECK(!svg_schema::is_element("path"));
    CHECK(svg_schema::accepts_attribute("rect", "x"));
    CHECK(svg_schema::accepts_attribute("rect", "opacity"));
    CHECK(svg_schema::accepts_attribute("svg", "viewBox"));
    CHECK(svg_schema::accepts_attribute("g", "data-kind"));
    CHECK(!svg_schema::accepts_attribute("rect", "viewBox"));
    CHECK(svg_schema::accepts_attribute("text", "font-size"));
    CHECK(svg_schema::accepts_attribute("textPath", "xlink:href"));
    CHECK(!svg_schema::accepts_attribute("g", "text-anchor"));
    const std::optional<svg_schema::ElementSchema> root =
        svg_schema::schema_for("svg");
    CHECK(root.has_value());
    if (root) CHECK(root->family == svg_schema::ElementFamily::Container);
}

void check_colors() {
    CHECK(named_color_count == 148);
    for (std::size_t index = 0; index < named_color_count; ++index) {
        const auto id = static_cast<Color::NamedColorId>(index);
        const std::string_view text = named_color_text(id);
        CHECK(!text.empty());
        CHECK(named_color_of(text) == id);
    }
    CHECK(named_color_of("RebeccaPurple") ==
          Color::NamedColorId::RebeccaPurple);
    CHECK(named_color_of("AQUA") == Color::NamedColorId::Aqua);
    CHECK(named_color_of("cyan") == Color::NamedColorId::Cyan);
    CHECK(std::holds_alternative<Color::Named>(
        Color{Color::Named{Color::NamedColorId::Red}}.specific));
    CHECK(to_text(Color{Color::Named{Color::NamedColorId::RebeccaPurple}}) ==
          "rebeccapurple");
    CHECK(to_text(Color{Color::System{Color::SystemColorId::CanvasText}}) ==
          "canvastext");
    CHECK(to_text(Color{Color::RGB{0x12, 0x34, 0xab}}) == "#1234ab");
    CHECK(to_text(Color{Color::FuncRGB{1, 2, 3}}) == "rgb(1,2,3)");
    CHECK(to_text(Paint{PaintServer{
              "url(#paint)",
              Color{Color::Named{Color::NamedColorId::Red}}}}) ==
          "url(#paint) red");
}

void check_xml_snapshot() {
    const XmlReadResult parsed = read_xml(
        "<?xml version=\"1.0\"?><!-- ignored --><root a=\"1\">"
        "<child>text &amp; <![CDATA[more]]></child></root>");
    CHECK(std::holds_alternative<XmlSnapshot>(parsed));
    if (!std::holds_alternative<XmlSnapshot>(parsed)) return;
    const XmlSnapshot& snapshot = std::get<XmlSnapshot>(parsed);
    CHECK(snapshot.nodes[snapshot.root].name == "root");
    const auto& children = snapshot.nodes[snapshot.root].children;
    CHECK(children.size() == 1);
    if (children.size() != 1) return;
    const XmlNode& child = snapshot.nodes[children.front()];
    std::string text;
    for (const std::size_t part : child.children) {
        text += snapshot.nodes[part].text;
    }
    CHECK(text == "text & more");
}

void check_xml_errors() {
    const XmlReadResult malformed = read_xml("<root>");
    CHECK(std::holds_alternative<XmlReadError>(malformed));
    if (std::holds_alternative<XmlReadError>(malformed)) {
        const XmlReadError& error = std::get<XmlReadError>(malformed);
        CHECK(error.kind == XmlReadError::Kind::Malformed);
        CHECK(error.line != 0);
    }
    const XmlReadResult empty = read_xml("  \n");
    CHECK(std::holds_alternative<XmlReadError>(empty));
    if (std::holds_alternative<XmlReadError>(empty)) {
        CHECK(std::get<XmlReadError>(empty).kind == XmlReadError::Kind::NoRoot);
    }
}

}  // namespace

void check_schema_and_xml() {
    check_schema_tables();
    check_colors();
    check_xml_snapshot();
    check_xml_errors();
}

}  // namespace svg_io_test
