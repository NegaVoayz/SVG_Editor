#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

#include "ElementName.hh"
#include "SvgFields.hh"
#include "SvgReader.hh"
#include "SvgSchema.hh"
#include "SvgValueReader.hh"

namespace svg_reader_detail {

struct SvgParseFailure {
    SvgDiagnostic diagnostic;
};

enum class Content {
    None,
    Elements,
    TextAndElements,
};

bool whitespace_only(std::string_view text);
bool namespace_declaration(std::string_view name);
Content content_of(svg_schema::ElementFamily family);

template<typename Variant, typename Action>
void for_each_alternative(Action&& action) {
    [&action]<std::size_t... Index>(std::index_sequence<Index...>) {
        (static_cast<void>(
             action(std::variant_alternative_t<Index, Variant>{})),
         ...);
    }(std::make_index_sequence<std::variant_size_v<Variant>>{});
}

class SvgReader;

template<typename T>
Shape::Kinds read_shape_payload(const SvgReader& reader, const XmlNode& node);

template<typename T>
Text::Kinds read_text_payload(const SvgReader& reader, const XmlNode& node);

template<typename T>
Container::Kinds read_container_payload(const SvgReader& reader,
                                        const XmlNode& node);

template<typename Value>
Value read_attribute_value(const SvgReader& reader, const XmlNode& node,
                           const XmlAttribute& attribute, bool nonnegative);

class SvgReader {
public:
    explicit SvgReader(const XmlSnapshot& xml) : xml_(xml) {}

    ParsedSvg read();

private:
    using ElementData = std::variant<Shape, Container, Text>;

    template<typename T>
    friend Shape::Kinds read_shape_payload(const SvgReader&,
                                           const XmlNode&);
    template<typename T>
    friend Text::Kinds read_text_payload(const SvgReader&, const XmlNode&);
    template<typename T>
    friend Container::Kinds read_container_payload(const SvgReader&,
                                                   const XmlNode&);
    template<typename Value>
    friend Value read_attribute_value(const SvgReader&, const XmlNode&,
                                      const XmlAttribute&, bool);

    [[noreturn]] void fail(SvgProblem problem, const XmlNode& node,
                           std::string attribute = {},
                           std::string value = {},
                           std::string detail = {}) const {
        throw SvgParseFailure{SvgDiagnostic{
            problem, node.line, std::string{Xml::local_name(node.name)},
            std::move(attribute), std::move(value), std::move(detail)}};
    }

    std::optional<std::reference_wrapper<const XmlAttribute>>
    exact_attribute(const XmlNode& node, std::string_view name) const {
        return Xml::attribute(node, name);
    }

    void require_nonnegative(const XmlNode& node, std::string_view name,
                             LengthPercentage value) const;

    template<typename Owner, typename Value, std::size_t AliasCount>
    std::optional<std::reference_wrapper<const XmlAttribute>> attribute_for(
        const XmlNode& node,
        const svg_fields::Field<Owner, Value, AliasCount>& field) const {
        if (const auto found = exact_attribute(node, field.name)) return found;
        for (const std::string_view alias : field.aliases) {
            if (const auto found = exact_attribute(node, alias)) return found;
        }
        return std::nullopt;
    }

    template<typename Owner, typename Value, std::size_t AliasCount>
    void read_field(const XmlNode& node, Owner& owner,
                    const svg_fields::Field<Owner, Value, AliasCount>& field)
        const {
        const auto attribute = attribute_for(node, field);
        if (!attribute) return;
        owner.*field.member = read_attribute_value<Value>(
            *this, node, attribute->get(), field.options.nonnegative);
    }

    template<typename Owner, typename Fields>
    void read_fields(const XmlNode& node, Owner& owner,
                     const Fields& fields) const {
        std::apply(
            [&](const auto&... field) {
                (read_field(node, owner, field), ...);
            },
            fields);
    }

    void read_common(const XmlNode& xml_node, SVGNode& element) const;
    Shape read_shape(const XmlNode& node, std::string_view element) const;
    Text read_text(const XmlNode& node, std::string_view element) const;
    Container read_container(const XmlNode& node,
                             std::string_view element) const;
    ElementData read_shape_data(const XmlNode& node,
                                std::string_view element) const;
    ElementData read_text_data(const XmlNode& node,
                               std::string_view element) const;
    ElementData read_container_data(const XmlNode& node,
                                    std::string_view element) const;
    void read_element_data(SVGNode& payload, const XmlNode& node,
                           std::string_view element,
                           svg_schema::ElementFamily family) const;
    void remember_id(const XmlNode& node, const std::string& id);
    std::size_t read_element(std::size_t xml_index);
    void validate_attributes(const XmlNode& node,
                             std::string_view element) const;
    void read_children(std::size_t node_index, const XmlNode& xml_node,
                       Content content);
    void read_text_child(std::size_t node_index, const XmlNode& child,
                         Content content);
    void validate_element_child(const XmlNode& child, Content content) const;
    void assign_missing_ids();
    void assign_missing_id(
        ParsedNode& node, std::unordered_set<std::string>& used,
        std::unordered_map<std::string, std::size_t>& next_numbers);
    static std::string next_generated_id(
        const std::string& element,
        const std::unordered_set<std::string>& used, std::size_t& next);

    const XmlSnapshot& xml_;
    ParsedSvg parsed_;
    std::unordered_set<std::string> explicit_ids_;
};

}  // namespace svg_reader_detail
