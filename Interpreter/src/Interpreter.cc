#include "Interpreter.hh"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "Document.hh"
#include "ElementName.hh"
#include "Exhaustive.hh"
#include "OperationValues.hh"

namespace svg_editor::interpreter {

namespace {

std::string escape_for_display(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        if (character == '"' || character == '\\') escaped.push_back('\\');
        escaped.push_back(character);
    }
    return escaped;
}

std::string quote_if_needed(std::string_view text) {
    if (!text.empty() && text.find_first_of(" \t\r\n\"\\") == std::string_view::npos) {
        return std::string{text};
    }
    return "\"" + escape_for_display(text) + "\"";
}

std::string quoted(std::string_view text) { return "\"" + escape_for_display(text) + "\""; }

std::string text_of(const Document& document, Id node) {
    std::string text;
    for (const Id child : document.children(node)) {
        const std::optional<Node> payload = document.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            text += std::get<PlainText>(*payload).content;
        }
    }
    return text;
}

std::optional<NodeRef> primary_target(const Intent& intent) {
    return std::visit(
        [](const auto& value) -> std::optional<NodeRef> {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Create>) {
                return std::visit(
                    [](const auto& create) -> std::optional<NodeRef> { return create.parent; },
                    value);
            } else if constexpr (std::is_same_v<T, Set>) {
                return std::visit(
                    [](const auto& attribute) -> std::optional<NodeRef> { return attribute.node; },
                    value);
            } else if constexpr (std::is_same_v<T, Group>) {
                if (value.nodes.empty()) return std::nullopt;
                return value.nodes.front();
            } else if constexpr (std::is_same_v<T, AddTo>) {
                return value.parent;
            } else if constexpr (std::is_same_v<T, Init> || std::is_same_v<T, Read> ||
                                 std::is_same_v<T, Save> || std::is_same_v<T, Zoom> ||
                                 std::is_same_v<T, ShowHistory> || std::is_same_v<T, Undo> ||
                                 std::is_same_v<T, Redo> || std::is_same_v<T, Checkout> ||
                                 std::is_same_v<T, SetCanvas>) {
                return std::nullopt;
            } else if constexpr (requires { value.node; }) {
                return value.node;
            } else {
                return std::nullopt;
            }
        },
        intent);
}

std::vector<NodeRef> all_refs(const Intent& intent) {
    std::vector<NodeRef> refs;
    std::visit(
        [&refs](const auto& value) {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Create>) {
                std::visit([&refs](const auto& create) { refs.push_back(create.parent); }, value);
            } else if constexpr (std::is_same_v<T, Set>) {
                std::visit([&refs](const auto& attribute) { refs.push_back(attribute.node); }, value);
            } else if constexpr (std::is_same_v<T, Group>) {
                for (const NodeRef& node : value.nodes) refs.push_back(node);
            } else if constexpr (std::is_same_v<T, AddTo>) {
                refs.push_back(value.parent);
                refs.push_back(value.node);
            } else if constexpr (requires { value.node; }) {
                refs.push_back(value.node);
            }
        },
        intent);
    return refs;
}

void add_length(std::vector<ir::Property>& properties, std::string name, LengthPercentage value) {
    properties.push_back(ir::Property{std::move(name), value});
}

void add_paint(std::vector<ir::Property>& properties, std::string name,
               const std::optional<Paint>& value) {
    if (value) properties.push_back(ir::Property{std::move(name), *value});
}

std::string canvas_side(const MaybeLengthPercentage& value) {
    const std::optional<LengthPercentage> present = present_length_percentage(value);
    if (!present) return "unset";
    if (std::holds_alternative<Length>(*present) &&
        std::get<Length>(*present).unit == Length::Unit::UserUnit) {
        return number_text(std::get<Length>(*present).value) + " user units";
    }
    return to_text(*present);
}

std::string canvas_size(const Container::SVG& canvas) {
    const std::optional<LengthPercentage> width = present_length_percentage(canvas.width);
    const std::optional<LengthPercentage> height = present_length_percentage(canvas.height);
    if (!width && !height) return "unsized";
    if (width && height && std::holds_alternative<Length>(*width) &&
        std::holds_alternative<Length>(*height) &&
        std::get<Length>(*width).unit == std::get<Length>(*height).unit) {
        const Length& w = std::get<Length>(*width);
        const Length& h = std::get<Length>(*height);
        const std::string unit = w.unit == Length::Unit::UserUnit
                                     ? " user units"
                                     : " " + std::string{unit_text(w.unit)};
        return number_text(w.value) + " x " + number_text(h.value) + unit;
    }
    return canvas_side(canvas.width) + " x " + canvas_side(canvas.height);
}

std::string node_label(const event::NodeName& name) {
    std::string label{name.element};
    if (!name.svg_id.empty()) label += "#" + quote_if_needed(name.svg_id);
    return label;
}

std::string element_label(const event::NodeName& name) { return node_label(name); }

std::string element_count_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " element" : " elements");
}

std::string element_count_suffix(std::size_t count) {
    return " (" + element_count_text(count) + ")";
}

std::string_view system_name(Length::Unit unit) {
    switch (unit) {
        case Length::Unit::Mm:
        case Length::Unit::Cm: return "metric";
        case Length::Unit::In:
        case Length::Unit::Pt:
        case Length::Unit::Px: return "imperial";
        case Length::Unit::UserUnit: return "a user unit, which is whatever the viewport says";
        case Length::Unit::Em: return "an em, which is a font metric";
        case Length::Unit::Ex: return "an ex, which is a font metric";
    }
    return "no system";
}

std::string edit_event_summary(const event::EditEvent& event);

std::string canvas_size_text(const MaybeLengthPercentage& width_value,
                             const MaybeLengthPercentage& height_value) {
    const std::optional<LengthPercentage> width = present_length_percentage(width_value);
    const std::optional<LengthPercentage> height = present_length_percentage(height_value);
    if (width && height && std::holds_alternative<Length>(*width) &&
        std::holds_alternative<Length>(*height) &&
        std::get<Length>(*width).unit == std::get<Length>(*height).unit) {
        const Length& w = std::get<Length>(*width);
        const Length& h = std::get<Length>(*height);
        return number_text(w.value) + "x" + number_text(h.value) +
               std::string{unit_text(w.unit)};
    }
    return (width ? to_text(*width) : std::string{"unset"}) + " x " +
           (height ? to_text(*height) : std::string{"unset"});
}

std::string edit_event_summary(const event::EditEvent& event) {
    return std::visit(
        [](const auto& value) -> std::string {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, event::Created>) {
                std::string message = element_label(value.node) + " created";
                if (value.parent_named) message += " in " + element_label(value.parent);
                return message;
            } else if constexpr (std::is_same_v<T, event::Deleted>) {
                std::string message = element_label(value.node) + " deleted";
                if (value.descendants != 0) message += element_count_suffix(value.descendants);
                return message;
            } else if constexpr (std::is_same_v<T, event::Moved>) {
                std::string message = element_label(value.node) + " moved by (" +
                                      to_text(value.dx) + ", " + to_text(value.dy) + ")";
                if (value.mode == EditMode::Cascade) message += element_count_suffix(value.nodes);
                return message;
            } else if constexpr (std::is_same_v<T, event::Scaled>) {
                std::string message =
                    element_label(value.node) + " scaled by " + number_text(value.factor);
                if (value.mode == EditMode::Cascade) message += element_count_suffix(value.nodes);
                return message;
            } else if constexpr (std::is_same_v<T, event::AddedTo>) {
                return element_label(value.node) + " moved to the end of " +
                       element_label(value.parent);
            } else if constexpr (std::is_same_v<T, event::MovedToFront>) {
                return element_label(value.node) + " moved to the front of " +
                       element_label(value.parent);
            } else if constexpr (std::is_same_v<T, event::MovedToBack>) {
                return element_label(value.node) + " moved to the back of " +
                       element_label(value.parent);
            } else if constexpr (std::is_same_v<T, event::Grouped>) {
                return element_label(value.node) + " created" +
                       element_count_suffix(value.members);
            } else if constexpr (std::is_same_v<T, event::Ungrouped>) {
                return element_label(value.erased) + " ungrouped into " +
                       element_label(value.parent) + element_count_suffix(value.members);
            } else if constexpr (std::is_same_v<T, event::AttributeSet>) {
                return element_label(value.node) + " updated: " +
                       quote_if_needed(value.attribute) + "=" + quote_if_needed(value.value);
            } else if constexpr (std::is_same_v<T, event::ContentSet>) {
                return element_label(value.node) + " updated: text=" + quoted(value.content);
            } else if constexpr (std::is_same_v<T, event::CanvasSet>) {
                const std::optional<LengthPercentage> width =
                    present_length_percentage(value.width);
                const std::optional<LengthPercentage> height =
                    present_length_percentage(value.height);
                return "the canvas is now " + (width ? to_text(*width) : std::string{"unset"}) +
                       " x " + (height ? to_text(*height) : std::string{"unset"}) +
                       ", and the history starts from here";
            } else if constexpr (std::is_same_v<T, event::NothingMoved>) {
                return "the offset is zero, nothing moved";
            } else if constexpr (std::is_same_v<T, event::AlreadyFront>) {
                return element_label(value.node) + " is already in front";
            } else if constexpr (std::is_same_v<T, event::AlreadyBack>) {
                return element_label(value.node) + " is already at the back";
            } else if constexpr (std::is_same_v<T, event::Initialized>) {
                return "canvas " + canvas_size_text(value.width, value.height) + " created";
            } else if constexpr (std::is_same_v<T, event::Opened>) {
                std::string message = "read " + quote_if_needed(value.path) + " (" +
                                      element_count_text(value.elements) + ")";
                for (const AssignedId& assigned : value.assigned_ids) {
                    if (assigned.original_id.empty()) {
                        message += "\nwarning: assigned id " + quote_if_needed(assigned.id) +
                                   " to unnamed <" + assigned.element + ">";
                    } else {
                        message += "\nwarning: id " + quoted(assigned.original_id) +
                                   " is reserved for the root, renamed <" + assigned.element +
                                   "> to " + quote_if_needed(assigned.id);
                    }
                }
                return message;
            } else if constexpr (std::is_same_v<T, event::Saved>) {
                return "saved to " + quote_if_needed(value.path) + " (" +
                       element_count_text(value.elements) + ")";
            } else if constexpr (std::is_same_v<T, event::PluginTransaction>) {
                return value.summary;
            } else {
                static_assert(always_false<T>, "no frontend summary for this edit event");
                return {};
            }
        },
        event);
}

std::string refusal_message(const Refusal& refusal) {
    return std::visit(
        [](const auto& value) -> std::string {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, fault::NoDocument>) {
                return "no document. use 'init' or 'read' first";
            } else if constexpr (std::is_same_v<T, fault::MissingShape>) {
                return "no such shape: " +
                       (std::holds_alternative<RootRef>(value.node)
                            ? std::string{"/"}
                            : quote_if_needed(std::get<SvgIdRef>(value.node).name));
            } else if constexpr (std::is_same_v<T, fault::MissingContainer>) {
                return "no such container: " +
                       (std::holds_alternative<RootRef>(value.node)
                            ? std::string{"/"}
                            : quote_if_needed(std::get<SvgIdRef>(value.node).name));
            } else if constexpr (std::is_same_v<T, fault::NotContainer>) {
                return "not a container: " +
                       (std::holds_alternative<RootRef>(value.node)
                            ? std::string{"/"}
                            : quote_if_needed(std::get<SvgIdRef>(value.node).name));
            } else if constexpr (std::is_same_v<T, fault::DuplicateId>) {
                return "id already exists: " + quote_if_needed(value.id);
            } else if constexpr (std::is_same_v<T, fault::InvalidId>) {
                return "invalid XML id: " + quote_if_needed(value.id);
            } else if constexpr (std::is_same_v<T, fault::ReservedId>) {
                return "id " + quoted(value.id) + " is reserved for the root";
            } else if constexpr (std::is_same_v<T, fault::DuplicateGroupMember>) {
                return "duplicate node in group: " +
                       (std::holds_alternative<RootRef>(value.node)
                            ? std::string{"/"}
                            : quote_if_needed(std::get<SvgIdRef>(value.node).name));
            } else if constexpr (std::is_same_v<T, fault::UnknownAttribute>) {
                return "unknown attribute: " + quote_if_needed(value.name);
            } else if constexpr (std::is_same_v<T, fault::CompositeMissingChild>) {
                return "composite " + element_label(value.composite) + " has no " +
                       quote_if_needed(value.child) + " child";
            } else if constexpr (std::is_same_v<T, fault::NegativeDimension>) {
                return quote_if_needed(value.attribute) + " must not be negative";
            } else if constexpr (std::is_same_v<T, fault::InvalidPoints>) {
                return "a polygon needs at least three coordinate pairs";
            } else if constexpr (std::is_same_v<T, fault::OpacityOutOfRange>) {
                return "opacity must be between 0 and 1, not " + number_text(value.value);
            } else if constexpr (std::is_same_v<T, fault::NonPositiveCanvas>) {
                return "canvas " + quote_if_needed(value.attribute) + " must be positive";
            } else if constexpr (std::is_same_v<T, fault::NonFiniteValue>) {
                return quote_if_needed(value.name) + " must be a finite number";
            } else if constexpr (std::is_same_v<T, fault::CannotUngroupNonContainer>) {
                return "cannot ungroup a shape or text node: " +
                       quote_if_needed(std::get<SvgIdRef>(value.node).name);
            } else if constexpr (std::is_same_v<T, fault::CannotUngroupComposite>) {
                return "cannot ungroup composite shape: " +
                       quote_if_needed(std::get<SvgIdRef>(value.node).name);
            } else if constexpr (std::is_same_v<T, fault::CannotGroupIntoOwnDescendant>) {
                return "cannot group a container into its own descendant: " +
                       quote_if_needed(std::get<SvgIdRef>(value.node).name);
            } else if constexpr (std::is_same_v<T, fault::CannotAddToOwnDescendant>) {
                return "cannot add a container to its own descendant: " +
                       quote_if_needed(std::get<SvgIdRef>(value.node).name);
            } else if constexpr (std::is_same_v<T, fault::CannotGroupTopLevelContainer>) {
                return "cannot group top-level container: " + quote_if_needed(value.name);
            } else if constexpr (std::is_same_v<T, fault::CannotUngroupTopLevelContainer>) {
                return "cannot ungroup top-level container: " + quote_if_needed(value.name);
            } else if constexpr (std::is_same_v<T, fault::ScaleFactorNotPositive>) {
                return "scale factor must be positive";
            } else if constexpr (std::is_same_v<T, fault::ZoomFactorNotPositive>) {
                return "zoom factor must be positive";
            } else if constexpr (std::is_same_v<T, fault::TransformHasNoScope>) {
                return "transform does not take cascade or restrict";
            } else if constexpr (std::is_same_v<T, fault::EmptyContainer>) {
                std::string message = "cannot move or scale an empty " +
                                      std::string{value.element == "g" ? "group" : "container"};
                if (value.element != "g") {
                    message = "cannot move or scale an empty <" + value.element + "> container";
                }
                return message + ": " + value.element + "#" + quote_if_needed(value.svg_id);
            } else if constexpr (std::is_same_v<T, fault::NoDirectParams>) {
                return "this node has no direct params";
            } else if constexpr (std::is_same_v<T, fault::RootCannotBeErased>) {
                return "the root cannot be erased";
            } else if constexpr (std::is_same_v<T, fault::RootHasNoSiblings>) {
                return "the root is the whole document: it has no siblings to stand in front of or behind";
            } else if constexpr (std::is_same_v<T, fault::EmptyGroup>) {
                return "a group needs at least one node to hold";
            } else if constexpr (std::is_same_v<T, fault::NothingToUndo>) {
                return "there is nothing left to undo";
            } else if constexpr (std::is_same_v<T, fault::UndoAfterIo>) {
                return "undo not allowed after io command";
            } else if constexpr (std::is_same_v<T, fault::NothingToRedo>) {
                return "there is nothing left to redo";
            } else if constexpr (std::is_same_v<T, fault::UnknownCommit>) {
                return "no such commit: " + std::to_string(value.commit);
            } else if constexpr (std::is_same_v<T, fault::NoRootElement>) {
                return "the document has no root element";
            } else if constexpr (std::is_same_v<T, fault::RootIsNotContainer>) {
                return "the root is not a container";
            } else if constexpr (std::is_same_v<T, fault::RootIsNotSvg>) {
                return "the root is not an <svg> element, so it has no canvas";
            } else if constexpr (std::is_same_v<T, fault::MissingSourcePath>) {
                return "this document came from nowhere yet: save <path> says where to write it";
            } else if constexpr (std::is_same_v<T, fault::CannotReadFile>) {
                return "cannot read file: " + quote_if_needed(value.path);
            } else if constexpr (std::is_same_v<T, fault::CannotWriteFile>) {
                return "cannot write file: " + quote_if_needed(value.path);
            } else if constexpr (std::is_same_v<T, fault::InvalidSvg>) {
                const SvgDiagnostic& diagnostic = value.diagnostic;
                std::string message = "cannot parse SVG";
                if (diagnostic.line != 0) message += " at line " + std::to_string(diagnostic.line);
                message += ": ";
                switch (diagnostic.problem) {
                    case SvgProblem::MalformedXml: return message + "malformed XML";
                    case SvgProblem::NoRootElement: return message + "the XML has no root element";
                    case SvgProblem::RootIsNotSvg: return message + "the root element must be <svg>";
                    case SvgProblem::UnsupportedElement:
                        return message + "unsupported element <" + diagnostic.element + ">";
                    case SvgProblem::UnsupportedAttribute:
                        return message + "unsupported attribute " +
                               quote_if_needed(diagnostic.attribute) + " on <" +
                               diagnostic.element + ">";
                    case SvgProblem::InvalidAttributeValue:
                        return message + "invalid value " + quote_if_needed(diagnostic.value) +
                               " for " + quote_if_needed(diagnostic.attribute) + " on <" +
                               diagnostic.element + ">";
                    case SvgProblem::DuplicateId:
                        return message + "duplicate id " + quote_if_needed(diagnostic.value);
                    case SvgProblem::InvalidId:
                        return message + "invalid id " + quote_if_needed(diagnostic.value);
                    case SvgProblem::UnexpectedText:
                        return message + "text outside a text element";
                }
                return message + "invalid SVG";
            } else if constexpr (std::is_same_v<T, fault::IncompatibleLengths>) {
                const std::string offset = to_text(value.offset);
                const std::string incoming = to_text(value.value);
                std::string message = "the offset " + offset + " does not add up with " + incoming;
                if (std::holds_alternative<Percentage>(value.offset) ||
                    std::holds_alternative<Percentage>(value.value)) {
                    message += ": a percentage has no sum with a length";
                } else {
                    message += ": " + offset + " is " +
                               std::string{system_name(std::get<Length>(value.offset).unit)} +
                               " and " + incoming + " is " +
                               std::string{system_name(std::get<Length>(value.value).unit)};
                }
                return message +
                       " - mm and cm are metric, in, pt and px are defined against the inch, and the two systems are not mixed";
            } else if constexpr (std::is_same_v<T, fault::TextCannotMove>) {
                return "a text node has no coordinates and no transform to move";
            } else if constexpr (std::is_same_v<T, fault::TextCannotScale>) {
                return "a text node has no coordinates and no transform to scale";
            } else if constexpr (std::is_same_v<T, fault::InternalError>) {
                return "internal error";
            } else if constexpr (std::is_same_v<T, fault::PluginError>) {
                return value.message;
            } else {
                static_assert(always_false<T>, "no frontend message for this refusal");
                return {};
            }
        },
        refusal);
}

std::string refusal_plugin(const Refusal& refusal) {
    if (const auto* plugin = std::get_if<fault::PluginError>(&refusal)) return plugin->plugin;
    return {};
}

std::string event_summary(const Event& event) {
    return std::visit(
        [](const auto& value) -> std::string {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, event::Undone>) {
                std::string message =
                    value.original
                        ? "undo: " + edit_event_summary(*value.original)
                        : "undone, at " + std::to_string(value.position) + " of " +
                              std::to_string(value.depth) + " edits";
                return message + " (HEAD " + std::to_string(value.checkout) + ")";
            } else if constexpr (std::is_same_v<T, event::Redone>) {
                std::string message =
                    value.original
                        ? "redo: " + edit_event_summary(*value.original)
                        : "redone, at " + std::to_string(value.position) + " of " +
                              std::to_string(value.depth) + " edits";
                return message + " (HEAD " + std::to_string(value.checkout) + ")";
            } else if constexpr (std::is_same_v<T, event::CheckedOut>) {
                std::string message = "checked out " + std::to_string(value.commit);
                if (value.no_effect) message += " (no effect)";
                return message;
            } else {
                return edit_event_summary(event::EditEvent{value});
            }
        },
        event);
}

}  // namespace

Interpreter::Interpreter(Document& document, Planner& planner)
    : document_(document), planner_(planner) {}

void Interpreter::merge(DataPluginSet& staged, const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        warnings_.push_back(source + ": " + warning);
    }
    for (const DataRegistration& registration : staged.registrations()) {
        const bool duplicate =
            std::any_of(data_.begin(), data_.end(), [&](const DataRegistration& existing) {
                return existing.descriptor.id == registration.descriptor.id;
            });
        if (duplicate) {
            warnings_.push_back(source + ": duplicate frontend type '" +
                                registration.descriptor.id + "'; keeping the first");
            continue;
        }
        data_.push_back(registration);
    }
}

void Interpreter::merge(OperationPluginSet& staged, const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        warnings_.push_back(source + ": " + warning);
    }
    for (const OperationRegistration& registration : staged.registrations()) {
        const bool duplicate_interceptor =
            registration.intercept != nullptr &&
            std::any_of(operations_.begin(), operations_.end(),
                        [&](const OperationRegistration& existing) {
                            return existing.type_id == registration.type_id &&
                                   existing.intercept != nullptr;
                        });
        const bool duplicate_property =
            registration.set_property != nullptr &&
            std::any_of(operations_.begin(), operations_.end(),
                        [&](const OperationRegistration& existing) {
                            return existing.type_id == registration.type_id &&
                                   existing.set_property != nullptr;
                        });
        const bool duplicate_extension =
            registration.extension &&
            std::any_of(operations_.begin(), operations_.end(),
                        [&](const OperationRegistration& existing) {
                            return existing.extension &&
                                   existing.extension->phrase == registration.extension->phrase;
                        });
        if (duplicate_interceptor || duplicate_extension || duplicate_property) {
            warnings_.push_back(source + ": duplicate operation registration for '" +
                                registration.type_id + "'; keeping the first");
            continue;
        }
        if (!has_type(registration.type_id)) {
            warnings_.push_back(source + ": operation plugin names an unregistered type '" +
                                registration.type_id + "'");
            continue;
        }
        operations_.push_back(registration);
        if (registration.extension) {
            ExtensionBinding binding;
            binding.phrase = registration.extension->phrase;
            std::size_t begin = 0;
            while (begin < binding.phrase.size()) {
                const std::size_t end = binding.phrase.find(' ', begin);
                binding.words.push_back(binding.phrase.substr(
                    begin, end == std::string::npos ? std::string::npos : end - begin));
                if (end == std::string::npos) break;
                begin = end + 1;
            }
            binding.registration_index = operations_.size() - 1;
            extensions_.push_back(std::move(binding));
        }
    }
    std::sort(extensions_.begin(), extensions_.end(),
              [](const ExtensionBinding& left, const ExtensionBinding& right) {
                  return left.words.size() > right.words.size();
              });
}

bool Interpreter::has_operation_phrase(std::string_view phrase) const {
    return std::any_of(extensions_.begin(), extensions_.end(),
                       [&](const ExtensionBinding& binding) { return binding.phrase == phrase; });
}

std::string Interpreter::help() const {
    std::string result;
    for (const ExtensionBinding& binding : extensions_) {
        const OperationRegistration& registration = operations_[binding.registration_index];
        result += "           " + binding.phrase;
        if (binding.phrase.size() < 24) result.append(24 - binding.phrase.size(), ' ');
        else result += "  ";
        result += registration.extension->help;
        result += '\n';
    }
    return result;
}

bool Interpreter::has_type(std::string_view type_id) const {
    return std::any_of(data_.begin(), data_.end(), [&](const DataRegistration& registration) {
        return registration.descriptor.id == type_id;
    });
}

std::optional<ir::Entity> Interpreter::entity(std::string_view id) {
    const ProjectionIndex index = build_index();
    for (const IndexedEntity& entry : index.nodes) {
        if (!entry.hidden && entry.entity.id == id) return entry.entity;
    }
    return std::nullopt;
}

std::optional<ir::Entity> Interpreter::parent(std::string_view id) {
    const ProjectionIndex index = build_index();
    for (const IndexedEntity& entry : index.nodes) {
        if (entry.hidden || entry.entity.id != id) continue;
        return parent_entity(index, entry.node);
    }
    return std::nullopt;
}

std::optional<std::expected<operation::Operation, ir::Failure>> Interpreter::parse_operation(
    std::span<const std::string> words) {
    for (const ExtensionBinding& binding : extensions_) {
        if (words.size() < binding.words.size()) continue;
        bool matches = true;
        for (std::size_t index = 0; index < binding.words.size(); ++index) {
            if (words[index] != binding.words[index]) {
                matches = false;
                break;
            }
        }
        if (!matches) continue;

        const OperationRegistration& registration = operations_[binding.registration_index];
        try {
            std::expected<operation::ExtensionOperation, ir::Failure> parsed =
                registration.extension->parse(ParsedOperationView{
                    binding.phrase, words.subspan(binding.words.size())});
            if (!parsed) return std::unexpected(std::move(parsed.error()));
            if (parsed->type != registration.type_id) {
                return std::unexpected(ir::Failure{
                    registration.plugin_id, "bad-operation",
                    "operation parser returned type '" + parsed->type + "' instead of '" +
                        registration.type_id + "'"});
            }
            return operation::Operation{std::move(*parsed)};
        } catch (const std::exception& error) {
            return std::unexpected(
                ir::Failure{registration.plugin_id, "parse", error.what()});
        } catch (...) {
            return std::unexpected(
                ir::Failure{registration.plugin_id, "parse", "operation parsing failed"});
        }
    }
    return std::nullopt;
}

std::optional<NodeRef> Interpreter::backend_ref(const operation::EntityRef& reference) {
    if (reference.is_root()) return NodeRef{RootRef{}};
    if (reference.id.empty()) return std::nullopt;
    return NodeRef{SvgIdRef{reference.id}};
}

std::optional<Intent> Interpreter::translate_operation(const operation::Operation& operation) {
    return std::visit(
        [this](const auto& value) -> std::optional<Intent> {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, operation::Create>) {
                return std::visit(
                    [this](const auto& create) -> std::optional<Intent> {
                        using C = std::remove_cvref_t<decltype(create)>;
                        const std::optional<NodeRef> parent = backend_ref(create.parent);
                        if (!parent) return std::nullopt;
                        if constexpr (std::is_same_v<C, operation::CreateRect>) {
                            return Intent{Create{CreateRect{
                                create.id, create.x, create.y, create.width, create.height,
                                create.fill, *parent, create.parent_named}}};
                        } else if constexpr (std::is_same_v<C, operation::CreateCircle>) {
                            return Intent{Create{CreateCircle{
                                create.id, create.cx, create.cy, create.r, create.fill, *parent,
                                create.parent_named}}};
                        } else if constexpr (std::is_same_v<C, operation::CreateEllipse>) {
                            return Intent{Create{CreateEllipse{
                                create.id, create.cx, create.cy, create.rx, create.ry, create.fill,
                                *parent, create.parent_named}}};
                        } else if constexpr (std::is_same_v<C, operation::CreateLine>) {
                            return Intent{Create{CreateLine{
                                create.id, create.x1, create.y1, create.x2, create.y2,
                                create.stroke, *parent, create.parent_named}}};
                        } else if constexpr (std::is_same_v<C, operation::CreatePolygon>) {
                            return Intent{Create{CreatePolygon{
                                create.id, create.points, create.fill, *parent,
                                create.parent_named}}};
                        } else if constexpr (std::is_same_v<C, operation::CreateText>) {
                            return Intent{Create{CreateText{
                                create.id, create.x, create.y, create.content, *parent,
                                create.parent_named}}};
                        } else {
                            return Intent{Create{CreateGroup{
                                create.id, *parent, create.parent_named}}};
                        }
                    },
                    value);
            } else if constexpr (std::is_same_v<T, operation::Delete>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Delete{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::Move>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                if (!node) return std::nullopt;
                const EditTarget target =
                    value.target == operation::EditTarget::Transform
                        ? EditTarget::Transform
                        : value.target == operation::EditTarget::Params ? EditTarget::Params
                                                                       : EditTarget::Default;
                const EditScope scope =
                    value.scope == operation::EditScope::Cascade
                        ? EditScope::Cascade
                        : value.scope == operation::EditScope::Restrict ? EditScope::Restrict
                                                                       : EditScope::Default;
                return Intent{Move{*node, value.dx, value.dy, target, scope}};
            } else if constexpr (std::is_same_v<T, operation::ScaleBy>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                if (!node) return std::nullopt;
                const EditTarget target =
                    value.target == operation::EditTarget::Transform
                        ? EditTarget::Transform
                        : value.target == operation::EditTarget::Params ? EditTarget::Params
                                                                       : EditTarget::Default;
                const EditScope scope =
                    value.scope == operation::EditScope::Cascade
                        ? EditScope::Cascade
                        : value.scope == operation::EditScope::Restrict ? EditScope::Restrict
                                                                       : EditScope::Default;
                return Intent{ScaleBy{*node, value.factor, target, scope}};
            } else if constexpr (std::is_same_v<T, operation::Group>) {
                std::vector<NodeRef> nodes;
                for (const operation::EntityRef& node : value.nodes) {
                    const std::optional<NodeRef> backend = backend_ref(node);
                    if (!backend) return std::nullopt;
                    nodes.push_back(*backend);
                }
                return Intent{Group{value.id, std::move(nodes)}};
            } else if constexpr (std::is_same_v<T, operation::Ungroup>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Ungroup{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::AddTo>) {
                const std::optional<NodeRef> parent = backend_ref(value.parent);
                const std::optional<NodeRef> node = backend_ref(value.node);
                if (!parent || !node) return std::nullopt;
                return Intent{AddTo{*parent, *node}};
            } else if constexpr (std::is_same_v<T, operation::Front>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Front{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::Back>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Back{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::SetProperty>) {
                return std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::Undo>) {
                return Intent{Undo{}};
            } else if constexpr (std::is_same_v<T, operation::Redo>) {
                return Intent{Redo{}};
            } else if constexpr (std::is_same_v<T, operation::Checkout>) {
                return Intent{Checkout{value.commit, value.limit}};
            } else if constexpr (std::is_same_v<T, operation::SetCanvas>) {
                return Intent{SetCanvas{value.width, value.height}};
            } else if constexpr (std::is_same_v<T, operation::Init>) {
                return Intent{Init{value.width, value.height}};
            } else if constexpr (std::is_same_v<T, operation::ShowTree>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{ShowTree{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::Show>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Show{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, operation::ShowHistory>) {
                return Intent{ShowHistory{value.limit}};
            } else if constexpr (std::is_same_v<T, operation::Zoom>) {
                return Intent{Zoom{value.factor}};
            } else if constexpr (std::is_same_v<T, operation::Read>) {
                return Intent{Read{value.path}};
            } else if constexpr (std::is_same_v<T, operation::Save>) {
                return Intent{Save{value.path}};
            } else {
                return std::nullopt;
            }
        },
        operation);
}

Result Interpreter::dispatch(const operation::Operation& operation) {
    if (const auto* property = std::get_if<operation::SetProperty>(&operation)) {
        return dispatch_property(*property);
    }

    if (const auto* extension = std::get_if<operation::ExtensionOperation>(&operation)) {
        const auto registration =
            std::find_if(operations_.begin(), operations_.end(),
                         [&](const OperationRegistration& candidate) {
                             return candidate.type_id == extension->type && candidate.extension &&
                                    candidate.extension->phrase == extension->name;
                         });
        if (registration == operations_.end()) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{extension->type, "unknown-operation",
                                      "unknown plugin operation: " + extension->name}};
        }
        Session session{*this};
        try {
            return dispatch_plugin_result(
                registration->extension->translate(*extension, session));
        } catch (const std::exception& error) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{registration->plugin_id, "exception", error.what()}};
        } catch (...) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{registration->plugin_id, "exception",
                                      "operation translation failed"}};
        }
    }

    const std::optional<Intent> intent = translate_operation(operation);
    if (!intent) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "invalid-operation",
                                  "operation could not be translated to backend work"}};
    }
    return dispatch_intent(*intent);
}

Result Interpreter::dispatch_property(const operation::SetProperty& property) {
    const ProjectionIndex visibility = build_index();
    const std::optional<Id> anchor = visible_node(visibility, property.node);
    if (!anchor) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "missing-entity",
                                  "no such shape: " + quote_if_needed(property.node.id)}};
    }
    const std::optional<ir::Entity> target = entity_for(*anchor);
    if (!target) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "missing-entity",
                                  "no such shape: " + quote_if_needed(property.node.id)}};
    }

    Session session{*this};
    for (const OperationRegistration& registration : operations_) {
        if (registration.type_id != target->type || registration.set_property == nullptr) {
            continue;
        }
        try {
            const PluginResult result = registration.set_property(property, session, *anchor);
            if (result.disposition == Disposition::Pass) continue;
            return dispatch_plugin_result(result);
        } catch (const std::exception& error) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{registration.plugin_id, "exception", error.what()}};
        } catch (...) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{registration.plugin_id, "exception",
                                      "plugin property translation failed"}};
        }
    }
    const std::optional<NodeRef> node = backend_ref(property.node);
    if (!node) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "missing-entity",
                                  "no such shape: " + quote_if_needed(property.node.id)}};
    }
    const std::expected<Intent, ir::Failure> intent =
        translate_core_property(property, *node);
    if (!intent) return Result{ir::ResultKind::Change, intent.error()};
    return dispatch_intent(*intent);
}

std::expected<Intent, ir::Failure> Interpreter::translate_core_property(
    const operation::SetProperty& property, const NodeRef& node) const {
    const auto invalid = [&](std::string_view expected) {
        return ir::Failure{
            ir::ResultKind::Change, "", "invalid-value",
            "cannot read '" + property.value + "' as " + property.name + ": " +
                std::string{expected}};
    };

    if (property.name == "x" || property.name == "y" || property.name == "w" ||
        property.name == "h" || property.name == "cx" || property.name == "cy" ||
        property.name == "r" || property.name == "rx" || property.name == "ry" ||
        property.name == "x1" || property.name == "y1" || property.name == "x2" ||
        property.name == "y2" || property.name == "dx" || property.name == "dy" ||
        property.name == "stroke-width" || property.name == "width" ||
        property.name == "height" || property.name == "startOffset" ||
        property.name == "font-size") {
        const std::optional<LengthPercentage> value =
            operation::parse_length(property.value);
        if (!value) {
            return std::unexpected(
                invalid("a finite number with an SVG unit or a percentage"));
        }
        if (property.name == "x") return Intent{Set{SetX{node, *value}}};
        if (property.name == "y") return Intent{Set{SetY{node, *value}}};
        if (property.name == "w") return Intent{Set{SetW{node, *value}}};
        if (property.name == "h") return Intent{Set{SetH{node, *value}}};
        if (property.name == "cx") return Intent{Set{SetCx{node, *value}}};
        if (property.name == "cy") return Intent{Set{SetCy{node, *value}}};
        if (property.name == "r") return Intent{Set{SetR{node, *value}}};
        if (property.name == "rx") return Intent{Set{SetRx{node, *value}}};
        if (property.name == "ry") return Intent{Set{SetRy{node, *value}}};
        if (property.name == "x1") return Intent{Set{SetX1{node, *value}}};
        if (property.name == "y1") return Intent{Set{SetY1{node, *value}}};
        if (property.name == "x2") return Intent{Set{SetX2{node, *value}}};
        if (property.name == "y2") return Intent{Set{SetY2{node, *value}}};
        if (property.name == "dx") return Intent{Set{SetDx{node, *value}}};
        if (property.name == "dy") return Intent{Set{SetDy{node, *value}}};
        if (property.name == "stroke-width") {
            return Intent{Set{SetStrokeWidth{node, *value}}};
        }
        if (property.name == "width") return Intent{Set{SetWidth{node, *value}}};
        if (property.name == "height") return Intent{Set{SetHeight{node, *value}}};
        if (property.name == "startOffset") {
            return Intent{Set{SetStartOffset{node, *value}}};
        }
        return Intent{Set{SetFontSize{node, *value}}};
    }

    if (property.name == "xmlns") return Intent{Set{SetXmlns{node, property.value}}};
    if (property.name == "class") return Intent{Set{SetClass{node, property.value}}};
    if (property.name == "href") return Intent{Set{SetHref{node, property.value}}};
    if (property.name == "text") return Intent{Set{SetText{node, property.value}}};
    if (property.name == "content" || property.name == "label") {
        return Intent{Set{SetContent{node, property.value}}};
    }

    if (property.name == "fill" || property.name == "stroke") {
        const std::optional<Color> value = operation::parse_color(property.value);
        if (!value) {
            return std::unexpected(
                invalid("#rgb, #rrggbb, rgb(r,g,b), a named colour, none or currentColor"));
        }
        if (property.name == "fill") {
            return Intent{Set{SetFill{node, Paint{*value}}}};
        }
        return Intent{Set{SetStroke{node, Paint{*value}}}};
    }

    if (property.name == "opacity") {
        const std::optional<float> value = operation::parse_number(property.value);
        if (!value) return std::unexpected(invalid("a finite number"));
        return Intent{Set{SetOpacity{node, *value}}};
    }

    if (property.name == "transform") {
        if (property.value == "none") {
            return Intent{Set{SetTransform{node, Transform{}}}};
        }
        const std::optional<Transform> value =
            operation::parse_transform(property.value);
        if (!value) return std::unexpected(invalid("an SVG transform list or none"));
        return Intent{Set{SetTransform{node, *value}}};
    }

    if (property.name == "viewBox") {
        const std::optional<Container::ViewBox> value =
            operation::parse_view_box(property.value);
        if (!value) {
            return std::unexpected(ir::Failure{
                ir::ResultKind::Change, "", "invalid-value",
                "cannot read '" + property.value +
                    "' as a viewBox: four finite numbers, with a non-negative width and height"});
        }
        return Intent{Set{SetViewBox{node, *value}}};
    }

    if (property.name == "text-anchor") {
        const std::optional<Text::Anchor> value =
            operation::parse_text_anchor(property.value);
        if (!value) return std::unexpected(invalid("start, middle or end"));
        return Intent{Set{SetTextAnchor{node, *value}}};
    }

    if (property.name == "points") {
        const std::optional<std::vector<Shape::Point>> value =
            operation::parse_points(property.value);
        if (!value) {
            return std::unexpected(ir::Failure{
                ir::ResultKind::Change, "", "invalid-value",
                "a polygon needs at least three coordinate pairs"});
        }
        return Intent{Set{SetPoints{node, *value}}};
    }

    return std::unexpected(ir::Failure{
        ir::ResultKind::Change, "", "unknown-attribute",
        "unknown attribute: " + quote_if_needed(property.name)});
}

Result Interpreter::dispatch_plugin_result(const PluginResult& result) {
    if (result.disposition == Disposition::Pass) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "pass-without-translation",
                                  "operation plugin passed an extension operation"}};
    }
    if (result.disposition == Disposition::Refuse) {
        ir::Failure failure = result.failure;
        failure.kind = ir::ResultKind::Change;
        return Result{failure.kind, std::move(failure)};
    }
    if (result.disposition == Disposition::Report) {
        return Result{result.report.kind, result.report};
    }
    Session session{*this};
    return from_backend(session.apply_backend(result.edits, result.summary));
}

Result Interpreter::dispatch_intent(const Intent& intent) {
    const ProjectionIndex visibility = build_index();
    for (const NodeRef& reference : all_refs(intent)) {
        if (!std::holds_alternative<SvgIdRef>(reference)) continue;
        const std::string& id = std::get<SvgIdRef>(reference).name;
        for (const IndexedEntity& entry : visibility.nodes) {
            if (entry.hidden && entry.entity.id == id) {
                return Result{ir::ResultKind::Unknown,
                              ir::Failure{"", "missing-entity",
                                          "no such shape: " + quote_if_needed(id)}};
            }
        }
    }

    const std::optional<NodeRef> target = primary_target(intent);
    std::optional<Id> anchor;
    std::optional<ir::Entity> target_entity;
    if (target) {
        anchor = visible_node(visibility, operation::EntityRef{
                                              std::holds_alternative<SvgIdRef>(*target)
                                                  ? std::get<SvgIdRef>(*target).name
                                                  : std::string{}});
        if (anchor) target_entity = entity_for(*anchor);
    }

    Session session{*this};
    if (target_entity && anchor) {
        for (const OperationRegistration& registration : operations_) {
            if (registration.intercept == nullptr || registration.type_id != target_entity->type) {
                continue;
            }
            try {
                const PluginResult result = registration.intercept(intent, session, *anchor);
                if (result.disposition == Disposition::Pass) continue;
                return dispatch_plugin_result(result);
            } catch (const std::exception& error) {
                return Result{ir::ResultKind::Unknown,
                              ir::Failure{registration.plugin_id, "exception", error.what()}};
            } catch (...) {
                return Result{ir::ResultKind::Unknown,
                              ir::Failure{registration.plugin_id, "exception",
                                          "interpreter failed"}};
            }
        }
    }
    return from_backend(planner_.dispatch(intent));
}

Result Interpreter::from_backend(const Outcome& outcome) {
    const ir::ResultKind kind =
        outcome.kind == Kind::View
            ? ir::ResultKind::View
            : outcome.kind == Kind::Change
                  ? ir::ResultKind::Change
                  : outcome.kind == Kind::Context ? ir::ResultKind::Context
                                                 : ir::ResultKind::Unknown;
    if (const auto* refusal = std::get_if<Refusal>(&outcome.result)) {
        return Result{kind, translate_refusal(*refusal, kind)};
    }
    if (const auto* event = std::get_if<Event>(&outcome.result)) {
        return Result{kind, translate_event(*event)};
    }

    const View& view = outcome.view();
    if (std::holds_alternative<TreeView>(view)) {
        const TreeView& tree = std::get<TreeView>(view);
        if (tree.rows.empty()) return Result{kind, project_tree()};
        return Result{kind, project_tree(tree.rows.front().node)};
    }
    if (std::holds_alternative<NodeView>(view)) {
        return Result{kind, project_show(std::get<NodeView>(view).node)};
    }
    if (std::holds_alternative<HistoryView>(view)) {
        return Result{kind, translate_history(std::get<HistoryView>(view))};
    }
    if (std::holds_alternative<ZoomView>(view)) {
        return Result{kind, ir::ZoomView{std::get<ZoomView>(view).factor}};
    }
    if (std::holds_alternative<PluginText>(view)) {
        return Result{kind, ir::TextValue{std::get<PluginText>(view).text}};
    }
    return Result{kind, ir::Failure{"", "internal", "unexpected backend view"}};
}

ir::Report Interpreter::translate_event(const Event& event) const {
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.summary = event_summary(event);
    report.operation = "event";
    if (const auto* checkout = std::get_if<event::CheckedOut>(&event)) {
        report.timeline = translate_history(checkout->timeline);
    }
    return report;
}

ir::HistoryView Interpreter::translate_history(const HistoryView& history) const {
    const event::HistoryCursor& cursor = history.cursor.get();
    const event::HistoryEntries& entries = history.entries.get();
    ir::HistoryView result;
    result.baseline = cursor.baseline;
    result.head = cursor.head;
    result.position = cursor.position;
    result.depth = cursor.depth;
    result.limit = history.limit;
    result.entries.reserve(entries.size());
    for (const event::HistoryEntry& entry : entries) {
        result.entries.push_back(
            ir::HistoryEntryView{entry.position, entry.commit, edit_event_summary(entry.outcome)});
    }
    return result;
}

ir::Failure Interpreter::translate_refusal(const Refusal& refusal, ResultKind kind) const {
    return ir::Failure{kind, refusal_plugin(refusal),
                       std::visit(
                           [](const auto& value) {
                               using T = std::remove_cvref_t<decltype(value)>;
                               if constexpr (std::is_same_v<T, fault::PluginError>) return "plugin";
                               else if constexpr (std::is_same_v<T, fault::NoDocument>) return "no-document";
                               else if constexpr (std::is_same_v<T, fault::MissingShape>) return "missing-shape";
                               else if constexpr (std::is_same_v<T, fault::MissingContainer>) return "missing-container";
                               else if constexpr (std::is_same_v<T, fault::NotContainer>) return "not-container";
                               else if constexpr (std::is_same_v<T, fault::DuplicateId>) return "duplicate-id";
                               else if constexpr (std::is_same_v<T, fault::InvalidId>) return "invalid-id";
                               else if constexpr (std::is_same_v<T, fault::ReservedId>) return "reserved-id";
                               else if constexpr (std::is_same_v<T, fault::UnknownAttribute>) return "unknown-attribute";
                               else return "refused";
                           },
                           refusal),
                       refusal_message(refusal)};
}

ir::Entity Interpreter::standard_projection(Id node) {
    const std::optional<Node> payload = document_.node(node);
    if (!payload) return {};
    if (!std::holds_alternative<SVGNode>(*payload)) {
        ir::Entity entity;
        entity.type = "svg:text-node";
        entity.display_name = "text-node";
        entity.text = std::get<PlainText>(*payload).content;
        return entity;
    }

    const SVGNode& element = std::get<SVGNode>(*payload);
    ir::Entity entity;
    entity.id = element.identity_attr.id;
    entity.transform = document_.transform(node);
    entity.text = text_of(document_, node);
    if (!element.identity_attr.class_.empty()) {
        entity.properties.push_back(ir::Property{"class", element.identity_attr.class_});
    }

    if (std::holds_alternative<Shape>(element.data)) {
        const Shape& shape = std::get<Shape>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); }, shape.specific)};
        entity.type = "svg:" + entity.display_name;
        std::visit(
            [&properties = entity.properties](const auto& specific) {
                using T = std::remove_cvref_t<decltype(specific)>;
                if constexpr (std::is_same_v<T, Shape::Rect>) {
                    add_length(properties, "x", specific.x);
                    add_length(properties, "y", specific.y);
                    add_length(properties, "w", specific.w);
                    add_length(properties, "h", specific.h);
                } else if constexpr (std::is_same_v<T, Shape::Circle>) {
                    add_length(properties, "cx", specific.cx);
                    add_length(properties, "cy", specific.cy);
                    add_length(properties, "r", specific.r);
                } else if constexpr (std::is_same_v<T, Shape::Ellipse>) {
                    add_length(properties, "cx", specific.cx);
                    add_length(properties, "cy", specific.cy);
                    add_length(properties, "rx", specific.rx);
                    add_length(properties, "ry", specific.ry);
                } else if constexpr (std::is_same_v<T, Shape::Line>) {
                    add_length(properties, "x1", specific.x1);
                    add_length(properties, "y1", specific.y1);
                    add_length(properties, "x2", specific.x2);
                    add_length(properties, "y2", specific.y2);
                } else {
                    properties.push_back(
                        ir::Property{"points", points_text(specific.points, false)});
                }
            },
            shape.specific);
    } else if (std::holds_alternative<Container>(element.data)) {
        const Container& container = std::get<Container>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); }, container.specific)};
        entity.type = "svg:" + entity.display_name;
        if (std::holds_alternative<Container::Group>(container.specific)) {
            const std::string& data_kind =
                std::get<Container::Group>(container.specific).data_kind;
            if (!data_kind.empty()) {
                entity.properties.push_back(ir::Property{"data-kind", data_kind});
            }
        } else if (std::holds_alternative<Container::SVG>(container.specific)) {
            const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
            if (!canvas.xmlns.empty() && canvas.xmlns != Container::SVG::default_xmlns) {
                entity.properties.push_back(ir::Property{"xmlns", canvas.xmlns});
            }
            entity.properties.push_back(ir::Property{"", "(" + canvas_size(canvas) + ")"});
            if (canvas.view_box) {
                entity.properties.push_back(ir::Property{"viewBox", to_text(*canvas.view_box)});
            }
        }
    } else {
        const Text& text = std::get<Text>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); }, text.specific)};
        entity.type = "svg:" + entity.display_name;
        const std::optional<LengthPercentage> x =
            present_length_percentage(text.common.x);
        const std::optional<LengthPercentage> y =
            present_length_percentage(text.common.y);
        if (x && y) {
            entity.properties.push_back(
                ir::Property{"", "(" + to_text(*x) + "," + to_text(*y) + ")"});
        } else if (x) {
            entity.properties.push_back(ir::Property{"x", *x});
        } else if (y) {
            entity.properties.push_back(ir::Property{"y", *y});
        }
        if (const std::optional<LengthPercentage> dx =
                present_length_percentage(text.common.dx)) {
            entity.properties.push_back(ir::Property{"dx", *dx});
        }
        if (const std::optional<LengthPercentage> dy =
                present_length_percentage(text.common.dy)) {
            entity.properties.push_back(ir::Property{"dy", *dy});
        }
        if (text.common.text_anchor) {
            entity.properties.push_back(ir::Property{
                "text-anchor", std::string{text_anchor_text(*text.common.text_anchor)}});
        }
        if (const std::optional<LengthPercentage> font =
                present_length_percentage(text.common.font_size)) {
            entity.properties.push_back(ir::Property{"font-size", *font});
        }
    }

    add_paint(entity.properties, "fill", element.paint_attr.fill);
    add_paint(entity.properties, "stroke", element.paint_attr.stroke);
    if (const std::optional<LengthPercentage> width =
            present_length_percentage(element.paint_attr.stroke_width)) {
        entity.properties.push_back(ir::Property{"stroke-width", *width});
    }
    if (element.paint_attr.opacity) {
        entity.properties.push_back(
            ir::Property{"opacity", static_cast<double>(*element.paint_attr.opacity)});
    }
    return entity;
}

ir::Entity Interpreter::project_node(Id node) {
    Session session{*this};
    for (const DataRegistration& registration : data_) {
        try {
            if (std::optional<ProjectedEntity> projected = registration.project(node, session)) {
                return std::move(projected->entity);
            }
        } catch (...) {
            continue;
        }
    }
    return standard_projection(node);
}

std::optional<ir::Entity> Interpreter::entity_for(Id node) {
    const std::optional<Node> payload = document_.node(node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    return project_node(node);
}

Interpreter::ProjectionIndex Interpreter::build_index() {
    ProjectionIndex index;
    Session session{*this};
    std::vector<Id> stack;
    if (document_.has_document()) stack.push_back(document_.root());
    while (!stack.empty()) {
        const Id node = stack.back();
        stack.pop_back();
        const std::optional<Node> payload = document_.node(node);
        if (!payload || !std::holds_alternative<SVGNode>(*payload)) continue;

        ir::Entity entity = standard_projection(node);
        std::vector<Id> hidden;
        for (const DataRegistration& registration : data_) {
            try {
                if (std::optional<ProjectedEntity> projected =
                        registration.project(node, session)) {
                    entity = std::move(projected->entity);
                    hidden = std::move(projected->hidden);
                    break;
                }
            } catch (...) {
                continue;
            }
        }
        index.nodes.push_back(IndexedEntity{node, std::move(entity), false});
        for (const Id child : hidden) index.hidden.push_back(child);
        std::vector<Id> children = document_.children(node);
        for (auto child = children.rbegin(); child != children.rend(); ++child) {
            stack.push_back(*child);
        }
    }
    for (IndexedEntity& entry : index.nodes) {
        std::optional<Id> current = entry.node;
        while (current) {
            if (std::find(index.hidden.begin(), index.hidden.end(), *current) !=
                index.hidden.end()) {
                entry.hidden = true;
                break;
            }
            current = document_.parent(*current);
        }
    }
    return index;
}

std::optional<ir::Entity> Interpreter::parent_entity(const ProjectionIndex& index, Id node) {
    const std::optional<Id> parent = document_.parent(node);
    if (!parent) return std::nullopt;
    for (const IndexedEntity& entry : index.nodes) {
        if (entry.node == *parent && !entry.hidden) return entry.entity;
    }
    return std::nullopt;
}

ir::TreeView Interpreter::project_tree(std::optional<Id> root) {
    ir::TreeView view;
    const ProjectionIndex index = build_index();
    if (!document_.has_document()) return view;
    const Id start = root.value_or(document_.root());

    std::function<void(Id, std::size_t, bool)> append =
        [&](Id node, std::size_t depth, bool last) {
            const auto entry =
                std::find_if(index.nodes.begin(), index.nodes.end(),
                             [node](const IndexedEntity& item) { return item.node == node; });
            if (entry == index.nodes.end() || entry->hidden) return;
            std::vector<Id> visible_children;
            for (const Id child : document_.children(node)) {
                if (std::none_of(index.nodes.begin(), index.nodes.end(),
                                 [&](const IndexedEntity& item) {
                                     return item.node == child && item.hidden;
                                 })) {
                    visible_children.push_back(child);
                }
            }
            view.rows.push_back(ir::TreeRow{depth, last, entry->entity});
            for (std::size_t position = 0; position < visible_children.size(); ++position) {
                append(visible_children[position], depth + 1,
                       position + 1 == visible_children.size());
            }
        };
    append(start, 0, true);
    return view;
}

ir::NodeView Interpreter::project_show(Id node) {
    const ProjectionIndex index = build_index();
    ir::NodeView view;
    view.entity = project_node(node);
    view.parent = parent_entity(index, node);
    return view;
}

std::optional<Id> Interpreter::visible_node(const ProjectionIndex& index,
                                            const operation::EntityRef& reference) {
    if (reference.is_root()) {
        return document_.has_document() ? std::optional<Id>{document_.root()} : std::nullopt;
    }
    if (reference.id == "svg" && document_.has_document()) {
        return document_.root();
    }
    for (const IndexedEntity& entry : index.nodes) {
        if (!entry.hidden && entry.entity.id == reference.id) return entry.node;
    }
    return std::nullopt;
}

bool Interpreter::Session::has_document() const { return interpreter_.document_.has_document(); }
Id Interpreter::Session::root() const { return interpreter_.document_.root(); }
std::optional<Node> Interpreter::Session::node(Id id) const {
    return interpreter_.document_.node(id);
}
bool Interpreter::Session::has_node(Id id) const {
    return interpreter_.document_.has_node(id);
}
std::vector<Id> Interpreter::Session::children(Id parent) const {
    return interpreter_.document_.children(parent);
}
std::optional<Id> Interpreter::Session::parent(Id node) const {
    return interpreter_.document_.parent(node);
}
std::optional<Id> Interpreter::Session::find(std::string_view svg_id) const {
    return interpreter_.document_.find(svg_id);
}
Transform Interpreter::Session::transform(Id node) const {
    return interpreter_.document_.transform(node);
}
std::size_t Interpreter::Session::element_count() const {
    return interpreter_.document_.element_count();
}
Outcome Interpreter::Session::dispatch_backend(const Intent& intent) {
    return interpreter_.planner_.dispatch(intent);
}
Outcome Interpreter::Session::apply_backend(std::span<const TreeChangeIntent> intents,
                                            std::string summary) {
    return interpreter_.planner_.dispatch_batch(intents, std::move(summary));
}

}  // namespace svg_editor::interpreter
