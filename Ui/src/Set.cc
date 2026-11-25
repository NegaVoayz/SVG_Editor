// `set <id> <attribute> <value>`: the attribute is the one word of the front end that
// decides a value's syntax rather than its place in the line. One row per attribute, so a
// word is either in this table or refused by the one place that knows the table; the type
// in the row is what makes the line a typed intent without a switch over attribute names.
#include "Set.hh"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Command.hh"
#include "Quoting.hh"
#include "SvgValue.hh"

namespace {

namespace op = svg_editor::operation;

// One attribute: the word that names it, and the reader that turns the value after it into
// the one instruction that writes it.
struct AttributeReader {
    std::string_view name;
    Request (*read)(const op::EntityRef& node, const std::string& word);
};

template<typename Attribute>
Request length_attribute(const op::EntityRef& node, const std::string& word) {
    return op::Operation{op::SetProperty{Attribute{node, length_of(word)}}};
}

template<typename Attribute>
Request paint_attribute(const op::EntityRef& node, const std::string& word) {
    return op::Operation{op::SetProperty{Attribute{node, Paint{color_of(word)}}}};
}

Request points_attribute(const op::EntityRef& node, const std::string& word) {
    return op::Operation{op::SetProperty{op::SetPoints{node, points_of(word)}}};
}

Request opacity_attribute(const op::EntityRef& node, const std::string& word) {
    const std::optional<float> value = SvgValue::parse_number(word);
    if (!value) {
        throw ParseFailed{"cannot read '" + word + "' as opacity: a finite number from 0 to 1"};
    }
    return op::Operation{op::SetProperty{op::SetOpacity{node, *value}}};
}

template<typename Attribute>
Request text_attribute(const op::EntityRef& node, const std::string& word) {
    return op::Operation{op::SetProperty{Attribute{node, word}}};
}

Request transform_attribute(const op::EntityRef& node, const std::string& word) {
    if (word == "none") {
        return op::Operation{op::SetProperty{op::SetTransform{node, Transform{}}}};
    }

    const std::optional<Transform> value = SvgValue::parse_transform(word);
    if (!value) {
        throw ParseFailed{"cannot read '" + word +
                          "' as a transform list: translate(x [y]), scale(x [y]), rotate(deg [cx cy]), "
                          "skewX(deg), skewY(deg), matrix(a b c d e f), or none"};
    }
    return op::Operation{op::SetProperty{op::SetTransform{node, *value}}};
}

Request view_box_attribute(const op::EntityRef& node, const std::string& word) {
    const std::optional<Container::ViewBox> value = SvgValue::parse_view_box(word);
    if (!value) {
        throw ParseFailed{"cannot read '" + word +
                          "' as a viewBox: four finite numbers, with a non-negative width and height"};
    }
    return op::Operation{op::SetProperty{op::SetViewBox{node, *value}}};
}

Request text_anchor_attribute(const op::EntityRef& node, const std::string& word) {
    const std::optional<Text::Anchor> value = SvgValue::parse_text_anchor(word);
    if (!value) {
        throw ParseFailed{"cannot read '" + word + "' as a text-anchor: start, middle or end"};
    }
    return op::Operation{op::SetProperty{op::SetTextAnchor{node, *value}}};
}

// Every attribute a node can carry, in the order the help groups them: geometry, paint and
// the transform any element has, the root's canvas, and the parts of a text. The names come
// from the attribute types, so the word this table looks up and the word the Editor refuses
// are one spelling.
constexpr AttributeReader attributes[] = {
    {op::SetX::name, length_attribute<op::SetX>},
    {op::SetY::name, length_attribute<op::SetY>},
    {op::SetW::name, length_attribute<op::SetW>},
    {op::SetH::name, length_attribute<op::SetH>},
    {op::SetCx::name, length_attribute<op::SetCx>},
    {op::SetCy::name, length_attribute<op::SetCy>},
    {op::SetR::name, length_attribute<op::SetR>},
    {op::SetRx::name, length_attribute<op::SetRx>},
    {op::SetRy::name, length_attribute<op::SetRy>},
    {op::SetX1::name, length_attribute<op::SetX1>},
    {op::SetY1::name, length_attribute<op::SetY1>},
    {op::SetX2::name, length_attribute<op::SetX2>},
    {op::SetY2::name, length_attribute<op::SetY2>},
    {op::SetDx::name, length_attribute<op::SetDx>},
    {op::SetDy::name, length_attribute<op::SetDy>},
    {op::SetStrokeWidth::name, length_attribute<op::SetStrokeWidth>},
    {op::SetWidth::name, length_attribute<op::SetWidth>},
    {op::SetHeight::name, length_attribute<op::SetHeight>},
    {op::SetStartOffset::name, length_attribute<op::SetStartOffset>},
    {op::SetXmlns::name, text_attribute<op::SetXmlns>},
    {op::SetViewBox::name, view_box_attribute},
    {op::SetTextAnchor::name, text_anchor_attribute},
    {op::SetFontSize::name, length_attribute<op::SetFontSize>},
    {op::SetClass::name, text_attribute<op::SetClass>},
    {op::SetFill::name, paint_attribute<op::SetFill>},
    {op::SetStroke::name, paint_attribute<op::SetStroke>},
    {op::SetOpacity::name, opacity_attribute},
    {op::SetTransform::name, transform_attribute},
    {op::SetHref::name, text_attribute<op::SetHref>},
    {op::SetText::name, text_attribute<op::SetText>},
    {op::SetContent::name, text_attribute<op::SetContent>},
    {op::SetLabel::name, text_attribute<op::SetLabel>},
    {op::SetPoints::name, points_attribute},
};

}  // namespace

Request parse_set(const Words& words) {
    expect(words.size(), 4, "set takes '<id> <attribute> <value>'");
    const op::EntityRef node = reference_of(words[1]);

    for (const AttributeReader& attribute : attributes) {
        if (attribute.name == words[2]) return attribute.read(node, words[3]);
    }
    throw ParseFailed{"error: unknown attribute: " + quote_if_needed(words[2])};
}

void register_set_command(CoreCommandRegistry& commands) {
    commands.add_command("set", parse_set);
    commands.add_help(CommandSection::Change, 50,
                      "           set <id> <attr> <value>   one attribute; id, parent and children are not attributes\n");
}
