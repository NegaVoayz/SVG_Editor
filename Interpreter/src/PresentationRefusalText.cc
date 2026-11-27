#include "Presentation.hh"

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <variant>

#include "BasicType.hh"
#include "Visitor.hh"

namespace svg_editor::interpreter::detail {

namespace {

std::string ref_text(std::string prefix, const NodeRef& reference) {
    return std::visit(
        Overload{
            [&prefix](const RootRef&) { return prefix + "/"; },
            [&prefix](const SvgIdRef& value) {
                return prefix + quote_if_needed(value.name);
            },
            [&prefix](const HandleRef& value) {
                return prefix + quote_if_needed("#" +
                                                std::to_string(value.id));
            },
        },
        reference);
}

std::string_view system_name(Length::Unit unit) {
    static constexpr std::array<std::string_view, 8> names{
        "a user unit, which is whatever the viewport says",
        "an em, which is a font metric",
        "an ex, which is a font metric",
        "imperial",
        "imperial",
        "metric",
        "metric",
        "imperial",
    };
    const auto index = static_cast<std::size_t>(unit);
    return index < names.size() ? names[index] : std::string_view{"no system"};
}

std::string malformed(const SvgDiagnostic&) { return "malformed XML"; }
std::string no_root(const SvgDiagnostic&) {
    return "the XML has no root element";
}
std::string root_not_svg(const SvgDiagnostic&) {
    return "the root element must be <svg>";
}
std::string unsupported_element(const SvgDiagnostic& value) {
    return "unsupported element <" + value.element + ">";
}
std::string unsupported_attribute(const SvgDiagnostic& value) {
    return "unsupported attribute " + quote_if_needed(value.attribute) +
           " on <" + value.element + ">";
}
std::string invalid_attribute(const SvgDiagnostic& value) {
    return "invalid value " + quote_if_needed(value.value) + " for " +
           quote_if_needed(value.attribute) + " on <" + value.element + ">";
}
std::string duplicate_id(const SvgDiagnostic& value) {
    return "duplicate id " + quote_if_needed(value.value);
}
std::string invalid_id(const SvgDiagnostic& value) {
    return "invalid id " + quote_if_needed(value.value);
}
std::string unexpected_text(const SvgDiagnostic&) {
    return "text outside a text element";
}

std::string diagnostic_text(const SvgDiagnostic& value) {
    using Description = std::string (*)(const SvgDiagnostic&);
    static constexpr std::array<Description, 9> descriptions{
        &malformed,       &no_root,          &root_not_svg,
        &unsupported_element, &unsupported_attribute, &invalid_attribute,
        &duplicate_id,    &invalid_id,       &unexpected_text,
    };
    std::string message = "cannot parse SVG";
    if (value.line != 0) {
        message += " at line " + std::to_string(value.line);
    }
    const auto index = static_cast<std::size_t>(value.problem);
    const std::string detail =
        index < descriptions.size() ? descriptions[index](value) : "invalid SVG";
    return message + ": " + detail;
}

struct RefusalText {
    std::string operator()(const fault::NoDocument&) const {
        return "no document. use 'init' or 'read' first";
    }
    std::string operator()(const fault::MissingShape& value) const {
        return ref_text("no such shape: ", value.node);
    }
    std::string operator()(const fault::MissingContainer& value) const {
        return ref_text("no such container: ", value.node);
    }
    std::string operator()(const fault::NotContainer& value) const {
        return ref_text("not a container: ", value.node);
    }
    std::string operator()(const fault::DuplicateId& value) const {
        return "id already exists: " + quote_if_needed(value.id);
    }
    std::string operator()(const fault::InvalidId& value) const {
        return "invalid XML id: " + quote_if_needed(value.id);
    }
    std::string operator()(const fault::ReservedId& value) const {
        return "id " + quoted(value.id) + " is reserved for the root";
    }
    std::string operator()(const fault::DuplicateGroupMember& value) const {
        return ref_text("duplicate node in group: ", value.node);
    }
    std::string operator()(const fault::UnknownAttribute& value) const {
        return "unknown attribute: " + quote_if_needed(value.name);
    }
    std::string operator()(const fault::CompositeMissingChild& value) const {
        return "composite " + element_label(value.composite) + " has no " +
               quote_if_needed(value.child) + " child";
    }
    std::string operator()(const fault::NegativeDimension& value) const {
        return quote_if_needed(value.attribute) + " must not be negative";
    }
    std::string operator()(const fault::InvalidPoints&) const {
        return "a polygon needs at least three coordinate pairs";
    }
    std::string operator()(const fault::OpacityOutOfRange& value) const {
        return "opacity must be between 0 and 1, not " +
               number_text(value.value);
    }
    std::string operator()(const fault::NonPositiveCanvas& value) const {
        return "canvas " + quote_if_needed(value.attribute) +
               " must be positive";
    }
    std::string operator()(const fault::NonFiniteValue& value) const {
        return quote_if_needed(value.name) + " must be a finite number";
    }
    std::string operator()(const fault::CannotUngroupNonContainer& value) const {
        return ref_text("cannot ungroup a shape or text node: ", value.node);
    }
    std::string operator()(const fault::CannotUngroupComposite& value) const {
        return ref_text("cannot ungroup composite shape: ", value.node);
    }
    std::string operator()(const fault::CannotGroupIntoOwnDescendant& value) const {
        return ref_text("cannot group a container into its own descendant: ",
                        value.node);
    }
    std::string operator()(const fault::CannotAddToOwnDescendant& value) const {
        return ref_text("cannot add a container to its own descendant: ",
                        value.node);
    }
    std::string operator()(const fault::CannotGroupTopLevelContainer& value) const {
        return "cannot group top-level container: " + quote_if_needed(value.name);
    }
    std::string operator()(const fault::CannotUngroupTopLevelContainer& value) const {
        return "cannot ungroup top-level container: " +
               quote_if_needed(value.name);
    }
    std::string operator()(const fault::ScaleFactorNotPositive&) const {
        return "scale factor must be positive";
    }
    std::string operator()(const fault::TransformHasNoScope&) const {
        return "transform does not take cascade or restrict";
    }
    std::string operator()(const fault::EmptyContainer& value) const {
        const std::string noun =
            value.element == "g" ? "group" : "container";
        const std::string label = value.element == "g"
                                      ? noun
                                      : "<" + value.element + "> container";
        return "cannot move or scale an empty " + label + ": " + value.element +
               "#" + quote_if_needed(value.svg_id);
    }
    std::string operator()(const fault::NoDirectParams&) const {
        return "this node has no direct params";
    }
    std::string operator()(const fault::RootCannotBeErased&) const {
        return "the root cannot be erased";
    }
    std::string operator()(const fault::RootHasNoSiblings&) const {
        return "the root is the whole document: it has no siblings to stand in "
               "front of or behind";
    }
    std::string operator()(const fault::EmptyGroup&) const {
        return "a group needs at least one node to hold";
    }
    std::string operator()(const fault::NothingToUndo&) const {
        return "there is nothing left to undo";
    }
    std::string operator()(const fault::UndoAfterIo&) const {
        return "undo not allowed after io command";
    }
    std::string operator()(const fault::NothingToRedo&) const {
        return "there is nothing left to redo";
    }
    std::string operator()(const fault::UnknownCommit& value) const {
        return "no such commit: " + std::to_string(value.commit);
    }
    std::string operator()(const fault::NoRootElement&) const {
        return "the document has no root element";
    }
    std::string operator()(const fault::RootIsNotContainer&) const {
        return "the root is not a container";
    }
    std::string operator()(const fault::RootIsNotSvg&) const {
        return "the root is not an <svg> element, so it has no canvas";
    }
    std::string operator()(const fault::MissingSourcePath&) const {
        return "this document came from nowhere yet: save <path> says where to "
               "write it";
    }
    std::string operator()(const fault::CannotReadFile& value) const {
        return "cannot read file: " + quote_if_needed(value.path);
    }
    std::string operator()(const fault::CannotWriteFile& value) const {
        return "cannot write file: " + quote_if_needed(value.path);
    }
    std::string operator()(const fault::CannotReadDirectory& value) const {
        return "cannot read directory: " + value.path;
    }
    std::string operator()(const fault::InvalidSvg& value) const {
        return diagnostic_text(value.diagnostic);
    }
    std::string operator()(const fault::IncompatibleLengths& value) const {
        const std::string offset = to_text(value.offset);
        const std::string incoming = to_text(value.value);
        std::string message =
            "the offset " + offset + " does not add up with " + incoming;
        if (std::holds_alternative<Percentage>(value.offset) ||
            std::holds_alternative<Percentage>(value.value)) {
            message += ": a percentage has no sum with a length";
        } else {
            message += ": " + offset + " is " +
                       std::string{system_name(
                           std::get<Length>(value.offset).unit)} +
                       " and " + incoming + " is " +
                       std::string{system_name(
                           std::get<Length>(value.value).unit)};
        }
        return message +
               " - mm and cm are metric, in, pt and px are defined against the "
               "inch, and the two systems are not mixed";
    }
    std::string operator()(const fault::TextCannotMove&) const {
        return "a text node has no coordinates and no transform to move";
    }
    std::string operator()(const fault::TextCannotScale&) const {
        return "a text node has no coordinates and no transform to scale";
    }
    std::string operator()(const fault::InternalError&) const {
        return "internal error";
    }
    std::string operator()(const fault::PluginError& value) const {
        return value.message;
    }
};

}  // namespace


std::string refusal_message(const Refusal& refusal) {
    return std::visit(RefusalText{}, refusal);
}

}  // namespace svg_editor::interpreter::detail
