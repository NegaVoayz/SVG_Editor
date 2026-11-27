#include "SvgReaderInternal.hh"

#include <array>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

namespace svg_reader_detail {

bool whitespace_only(std::string_view text) {
    for (const char character : text) {
        if (std::isspace(static_cast<unsigned char>(character)) == 0) {
            return false;
        }
    }
    return true;
}

bool namespace_declaration(std::string_view name) {
    return name == "xmlns" || name.starts_with("xmlns:");
}

Content content_of(svg_schema::ElementFamily family) {
    static constexpr std::array<Content, 3> contents{
        Content::None, Content::Elements, Content::TextAndElements};
    return contents[static_cast<std::size_t>(family)];
}

ParsedSvg SvgReader::read() {
    const XmlNode& root = xml_.nodes[xml_.root];
    if (root.kind != XmlNodeKind::Element ||
        Xml::local_name(root.name) != "svg") {
        throw SvgParseFailure{SvgDiagnostic{
            SvgProblem::RootIsNotSvg, root.line, root.name, {}, {}, {}}};
    }
    parsed_.root = read_element(xml_.root);
    assign_missing_ids();
    return std::move(parsed_);
}

void SvgReader::remember_id(const XmlNode& node, const std::string& id) {
    if (id.empty()) return;
    if (!valid_svg_id(id)) fail(SvgProblem::InvalidId, node, "id", id);
    if (reserved_svg_id(id)) return;
    if (!explicit_ids_.insert(id).second) {
        fail(SvgProblem::DuplicateId, node, "id", id);
    }
}

std::size_t SvgReader::read_element(std::size_t xml_index) {
    const XmlNode& xml_node = xml_.nodes[xml_index];
    const std::string_view element = Xml::local_name(xml_node.name);
    const std::optional<svg_schema::ElementSchema> schema =
        svg_schema::schema_for(element);
    if (!schema) {
        fail(SvgProblem::UnsupportedElement, xml_node, {}, {},
             std::string{element});
    }
    validate_attributes(xml_node, element);
    SVGNode payload;
    read_common(xml_node, payload);
    remember_id(xml_node, payload.identity_attr.id);
    read_element_data(payload, xml_node, element, schema->family);
    const std::size_t index = parsed_.nodes.size();
    parsed_.nodes.push_back(
        ParsedNode{Node{std::move(payload)}, std::string{element}, {}});
    read_children(index, xml_node, content_of(schema->family));
    return index;
}

void SvgReader::validate_attributes(const XmlNode& node,
                                    std::string_view element) const {
    for (const XmlAttribute& attribute : node.attributes) {
        if (namespace_declaration(attribute.name)) continue;
        if (!svg_schema::accepts_attribute(element, attribute.name)) {
            fail(SvgProblem::UnsupportedAttribute, node, attribute.name,
                 attribute.value);
        }
    }
}

void SvgReader::read_children(std::size_t node_index,
                              const XmlNode& xml_node, Content content) {
    for (const std::size_t child : xml_node.children) {
        const XmlNode& child_node = xml_.nodes[child];
        if (child_node.kind == XmlNodeKind::Text) {
            read_text_child(node_index, child_node, content);
            continue;
        }
        if (child_node.kind != XmlNodeKind::Element) continue;
        validate_element_child(child_node, content);
        const std::size_t child_index = read_element(child);
        parsed_.nodes[node_index].children.push_back(child_index);
    }
}

void SvgReader::read_text_child(std::size_t node_index,
                                const XmlNode& child, Content content) {
    if (content == Content::TextAndElements) {
        if (child.text.empty()) return;
        const std::size_t index = parsed_.nodes.size();
        parsed_.nodes.push_back(
            ParsedNode{Node{PlainText{child.text}}, "#text", {}});
        parsed_.nodes[node_index].children.push_back(index);
        return;
    }
    if (!whitespace_only(child.text)) {
        fail(SvgProblem::UnexpectedText, child, {}, {},
             "text outside a text element");
    }
}

void SvgReader::validate_element_child(const XmlNode& child,
                                       Content content) const {
    if (content == Content::None) {
        fail(SvgProblem::UnsupportedElement, child, {}, {},
             std::string{Xml::local_name(child.name)});
    }
    if (content != Content::TextAndElements) return;
    const std::string_view name = Xml::local_name(child.name);
    if (name != "tspan" && name != "textPath") {
        fail(SvgProblem::UnsupportedElement, child, {}, {},
             std::string{name});
    }
}

void SvgReader::assign_missing_ids() {
    std::unordered_set<std::string> used = explicit_ids_;
    std::unordered_map<std::string, std::size_t> next_numbers;
    for (std::size_t index = 0; index < parsed_.nodes.size(); ++index) {
        if (index == parsed_.root) continue;
        if (!std::holds_alternative<SVGNode>(parsed_.nodes[index].payload)) {
            continue;
        }
        assign_missing_id(parsed_.nodes[index], used, next_numbers);
    }
}

void SvgReader::assign_missing_id(
    ParsedNode& node, std::unordered_set<std::string>& used,
    std::unordered_map<std::string, std::size_t>& next_numbers) {
    SVGNode& element = std::get<SVGNode>(node.payload);
    const bool unnamed = element.identity_attr.id.empty();
    if (!unnamed && !reserved_svg_id(element.identity_attr.id)) return;
    std::string original =
        unnamed ? std::string{} : std::move(element.identity_attr.id);
    std::size_t& next = next_numbers[node.element];
    std::string generated = next_generated_id(node.element, used, next);
    used.insert(generated);
    element.identity_attr.id = generated;
    parsed_.assigned_ids.push_back(
        AssignedId{generated, node.element, std::move(original)});
}

std::string SvgReader::next_generated_id(
    const std::string& element, const std::unordered_set<std::string>& used,
    std::size_t& next) {
    ++next;
    std::string generated = element + std::to_string(next);
    while (used.contains(generated)) {
        ++next;
        generated = element + std::to_string(next);
    }
    return generated;
}

void SvgReader::read_common(const XmlNode& node, SVGNode& element) const {
    read_fields(node, element.identity_attr, svg_fields::identity_fields);
    read_fields(node, element.paint_attr, svg_fields::paint_fields);
    read_fields(node, element.transform_attr, svg_fields::transform_fields);
}

Shape SvgReader::read_shape(const XmlNode& node,
                            std::string_view element) const {
    std::optional<Shape> result;
    for_each_alternative<Shape::Kinds>([&](const auto& alternative) {
        using T = std::remove_cvref_t<decltype(alternative)>;
        if (result || element_name(alternative) != element) return;
        result = Shape{read_shape_payload<T>(*this, node)};
    });
    if (!result) {
        fail(SvgProblem::UnsupportedElement, node, {}, {},
             std::string{element});
    }
    return std::move(*result);
}

Text SvgReader::read_text(const XmlNode& node,
                          std::string_view element) const {
    Text text;
    text.child_attr = ChildAttr{};
    read_fields(node, text.common, svg_fields::text_common_fields);
    std::optional<Text::Kinds> specific;
    for_each_alternative<Text::Kinds>([&](const auto& alternative) {
        using T = std::remove_cvref_t<decltype(alternative)>;
        if (specific || element_name(alternative) != element) return;
        specific = read_text_payload<T>(*this, node);
    });
    if (!specific) {
        fail(SvgProblem::UnsupportedElement, node, {}, {},
             std::string{element});
    }
    text.specific = std::move(*specific);
    return text;
}

Container SvgReader::read_container(const XmlNode& node,
                                    std::string_view element) const {
    std::optional<Container::Kinds> specific;
    for_each_alternative<Container::Kinds>([&](const auto& alternative) {
        using T = std::remove_cvref_t<decltype(alternative)>;
        if (specific || element_name(alternative) != element) return;
        specific = read_container_payload<T>(*this, node);
    });
    if (!specific) {
        fail(SvgProblem::UnsupportedElement, node, {}, {},
             std::string{element});
    }
    Container container;
    container.child_attr = ChildAttr{};
    container.specific = std::move(*specific);
    return container;
}

SvgReader::ElementData SvgReader::read_shape_data(
    const XmlNode& node, std::string_view element) const {
    return read_shape(node, element);
}

SvgReader::ElementData SvgReader::read_text_data(
    const XmlNode& node, std::string_view element) const {
    return read_text(node, element);
}

SvgReader::ElementData SvgReader::read_container_data(
    const XmlNode& node, std::string_view element) const {
    return read_container(node, element);
}

void SvgReader::read_element_data(SVGNode& payload, const XmlNode& node,
                                  std::string_view element,
                                  svg_schema::ElementFamily family) const {
    using Reader =
        ElementData (SvgReader::*)(const XmlNode&, std::string_view) const;
    static constexpr std::array<Reader, 3> readers{
        &SvgReader::read_shape_data,
        &SvgReader::read_container_data,
        &SvgReader::read_text_data,
    };
    payload.data = (this->*readers[static_cast<std::size_t>(family)])(
        node, element);
}

}  // namespace svg_reader_detail

SvgReadResult read_svg(const XmlSnapshot& xml) {
    try {
        return svg_reader_detail::SvgReader{xml}.read();
    } catch (const svg_reader_detail::SvgParseFailure& failure) {
        return failure.diagnostic;
    }
}
