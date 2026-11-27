#include "Interpreter.hh"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>

#include "Document.hh"
#include "Brief.hh"
#include "ElementName.hh"
#include "Exhaustive.hh"
#include "OperationValues.hh"
#include "Read.hh"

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

std::string_view operation_name(ir::OperationKind kind) {
    switch (kind) {
        case ir::OperationKind::Init: return "init";
        case ir::OperationKind::ReadFile: return "read";
        case ir::OperationKind::Save: return "save";
        case ir::OperationKind::SetCanvas: return "canvas";
        case ir::OperationKind::ShowChildren: return "show children";
        case ir::OperationKind::ShowHistory: return "history";
        case ir::OperationKind::Undo: return "undo";
        case ir::OperationKind::Redo: return "redo";
        case ir::OperationKind::Checkout: return "checkout";
        case ir::OperationKind::CreateNode: return "create node";
        case ir::OperationKind::ShowNode: return "show";
        case ir::OperationKind::ReadProperty: return "read property";
        case ir::OperationKind::WriteProperty: return "write property";
        case ir::OperationKind::SetProperty: return "set";
        case ir::OperationKind::Move: return "move";
        case ir::OperationKind::Scale: return "scale";
        case ir::OperationKind::Delete: return "delete";
        case ir::OperationKind::Ungroup: return "ungroup";
        case ir::OperationKind::Front: return "front";
        case ir::OperationKind::Back: return "back";
        case ir::OperationKind::AddTo: return "addto";
        case ir::OperationKind::Group: return "group";
        case ir::OperationKind::HasChanged: return "has changed";
        case ir::OperationKind::Brief: return "brief";
        case ir::OperationKind::ListDirectory: return "dir";
    }
    return "operation";
}

std::string text_of(const Planner& planner, Id node) {
    std::string text;
    for (const Id child : planner.children(node)) {
        const std::optional<Node> payload = planner.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            text += std::get<PlainText>(*payload).content;
        }
    }
    return text;
}

std::vector<NodeRef> all_refs(const Intent& intent) {
    std::vector<NodeRef> refs;
    std::visit(
        [&refs](const auto& value) {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Create>) {
                std::visit([&refs](const auto& create) { refs.push_back(create.parent); }, value);
            } else if constexpr (std::is_same_v<T, CreateNode>) {
                refs.push_back(value.parent);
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

FieldValue field_value(const ir::Value& value) {
    return std::visit([](const auto& item) -> FieldValue { return item; }, value);
}

template<typename T>
std::optional<event::EditEvent> edit_event_of(const T& value) {
    if constexpr (std::is_constructible_v<event::EditEvent, T>) {
        return event::EditEvent{value};
    } else {
        return std::nullopt;
    }
}

std::optional<event::EditEvent> edit_event_of(const Event& event) {
    return std::visit(
        [](const auto& value) -> std::optional<event::EditEvent> {
            using T = std::remove_cvref_t<decltype(value)>;
            return edit_event_of<T>(value);
        },
        event);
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
            } else if constexpr (std::is_same_v<T, fault::CannotReadDirectory>) {
                return "cannot read directory: " + value.path;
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
        if (data_by_type_.contains(registration.descriptor.id)) {
            warnings_.push_back(source + ": duplicate frontend type '" +
                                registration.descriptor.id + "'; keeping the first");
            continue;
        }
        data_by_type_.emplace(registration.descriptor.id, data_.size());
        data_.push_back(registration);
    }
}

void Interpreter::merge(OperationPluginSet& staged, const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        warnings_.push_back(source + ": " + warning);
    }
    for (const OperationRegistration& registration : staged.registrations()) {
        if (!has_type(registration.type_id)) {
            warnings_.push_back(source + ": operation plugin names an unregistered type '" +
                                registration.type_id + "'");
            continue;
        }

        auto [located, inserted] = handlers_by_type_.try_emplace(
            registration.type_id, TypeHandlers{registration.plugin_id, {}});
        TypeHandlers& handlers = located->second;
        if (inserted) handlers.plugin_id = registration.plugin_id;

        for (const TypeOperationRegistration& operation : registration.handlers) {
            if (!handlers.operations.emplace(operation.kind, operation.handle).second) {
                warnings_.push_back(source + ": duplicate operation handler for '" +
                                    registration.type_id + "'; keeping the first");
            }
        }
    }
}

void Interpreter::merge(BriefPluginSet& staged, const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        warnings_.push_back(source + ": " + warning);
    }
    for (const BriefRegistration& registration : staged.registrations()) {
        if (!registration.type_id.empty() &&
            !has_type(registration.type_id)) {
            warnings_.push_back(source + ": brief plugin names an unregistered type '" +
                                registration.type_id + "'");
            continue;
        }
        briefs_.push_back(registration);
    }
}

bool Interpreter::has_type(std::string_view type_id) const {
    return data_by_type_.contains(type_id);
}

ir::TreeView Interpreter::tree() {
    ReadSession flow{*this};
    ir::Result result = ir::read_tree(flow);
    if (!result.ok()) return {};
    const auto* view = std::get_if<ir::View>(&result.result);
    if (view == nullptr) return {};
    const auto* tree = std::get_if<ir::TreeView>(view);
    return tree == nullptr ? ir::TreeView{} : *tree;
}

std::optional<ir::Entity> Interpreter::entity(std::string_view id) {
    const ProjectionIndex index = build_index();
    const auto entry = index.by_id.find(id);
    if (entry == index.by_id.end() || index.nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return index.nodes[entry->second].entity;
}

std::optional<ir::Entity> Interpreter::parent(std::string_view id) {
    const ProjectionIndex index = build_index();
    const auto entry = index.by_id.find(id);
    if (entry == index.by_id.end() || index.nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return parent_entity(index, index.nodes[entry->second].node);
}

std::optional<NodeRef> Interpreter::backend_ref(const ir::EntityRef& reference) const {
    if (reference.is_root()) return NodeRef{RootRef{}};
    if (reference.id.empty()) return std::nullopt;
    return NodeRef{SvgIdRef{reference.id}};
}

std::optional<Id> Interpreter::resolve_raw_entity(
    const ir::EntityRef& reference) const {
    if (reference.is_root() || reference.id == "svg") {
        return planner_.has_document()
                   ? std::optional<Id>{planner_.root()}
                   : std::nullopt;
    }
    return direct_node(reference.id);
}

std::optional<Id> Interpreter::direct_node(std::string_view id) const {
    if (id == "svg") {
        const Id root = planner_.root();
        return root == no_id ? std::nullopt : std::optional<Id>{root};
    }
    return planner_.find(id);
}

std::optional<NodeView> Interpreter::backend_node(Id node) {
    const Outcome outcome =
        planner_.dispatch(Show{NodeRef{HandleRef{node}}});
    if (!outcome.ok()) return std::nullopt;
    const auto* view = std::get_if<NodeView>(&outcome.view());
    return view == nullptr ? std::nullopt : std::optional<NodeView>{*view};
}

std::vector<Id> Interpreter::backend_children(Id node) {
    const Outcome outcome =
        planner_.dispatch(ShowChildren{NodeRef{HandleRef{node}}});
    if (!outcome.ok()) return {};
    const auto* view = std::get_if<ChildrenView>(&outcome.view());
    if (view == nullptr) return {};
    std::vector<Id> children;
    children.reserve(view->children.size());
    for (const ChildView& child : view->children) {
        children.push_back(child.node);
    }
    return children;
}

std::optional<Id> Interpreter::resolve_entity(const ir::EntityRef& reference,
                                              bool include_hidden) {
    if (reference.is_root()) {
        const Id root = planner_.root();
        return root == no_id ? std::nullopt : std::optional<Id>{root};
    }
    if (reference.id == "svg") {
        const Id root = planner_.root();
        return root == no_id ? std::nullopt : std::optional<Id>{root};
    }
    if (include_hidden) return direct_node(reference.id);
    const ProjectionIndex index = build_index();
    return visible_node(index, reference);
}

std::optional<Intent> Interpreter::translate_operation(const ir::Operation& operation) {
    return std::visit(
        [this](const auto& value) -> std::optional<Intent> {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, ir::CreateNode>) {
                const std::optional<NodeRef> parent = backend_ref(value.parent);
                if (!parent) return std::nullopt;
                constexpr std::string_view prefix = "svg:";
                if (!value.type.starts_with(prefix) || value.type.size() == prefix.size()) {
                    return std::nullopt;
                }
                return Intent{CreateNode{value.id,
                                         value.type.substr(prefix.size()),
                                         *parent, value.parent_named}};
            } else if constexpr (std::is_same_v<T, ir::Delete>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Delete{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::Move>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                if (!node) return std::nullopt;
                const EditTarget target =
                    value.target == ir::EditTarget::Transform
                        ? EditTarget::Transform
                        : value.target == ir::EditTarget::Params ? EditTarget::Params
                                                                       : EditTarget::Default;
                const EditScope scope =
                    value.scope == ir::EditScope::Cascade
                        ? EditScope::Cascade
                        : value.scope == ir::EditScope::Restrict ? EditScope::Restrict
                                                                       : EditScope::Default;
                return Intent{Move{*node, value.dx, value.dy, target, scope}};
            } else if constexpr (std::is_same_v<T, ir::ScaleBy>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                if (!node) return std::nullopt;
                const EditTarget target =
                    value.target == ir::EditTarget::Transform
                        ? EditTarget::Transform
                        : value.target == ir::EditTarget::Params ? EditTarget::Params
                                                                       : EditTarget::Default;
                const EditScope scope =
                    value.scope == ir::EditScope::Cascade
                        ? EditScope::Cascade
                        : value.scope == ir::EditScope::Restrict ? EditScope::Restrict
                                                                       : EditScope::Default;
                return Intent{ScaleBy{*node, value.factor, target, scope}};
            } else if constexpr (std::is_same_v<T, ir::Group>) {
                std::vector<NodeRef> nodes;
                for (const ir::EntityRef& node : value.nodes) {
                    const std::optional<NodeRef> backend = backend_ref(node);
                    if (!backend) return std::nullopt;
                    nodes.push_back(*backend);
                }
                return Intent{Group{value.id, std::move(nodes)}};
            } else if constexpr (std::is_same_v<T, ir::Ungroup>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Ungroup{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::AddTo>) {
                const std::optional<NodeRef> parent = backend_ref(value.parent);
                const std::optional<NodeRef> node = backend_ref(value.node);
                if (!parent || !node) return std::nullopt;
                return Intent{AddTo{*parent, *node}};
            } else if constexpr (std::is_same_v<T, ir::Front>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Front{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::Back>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Back{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::SetProperty>) {
                return std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::Undo>) {
                return Intent{Undo{}};
            } else if constexpr (std::is_same_v<T, ir::Redo>) {
                return Intent{Redo{}};
            } else if constexpr (std::is_same_v<T, ir::Checkout>) {
                return Intent{Checkout{value.commit, value.limit}};
            } else if constexpr (std::is_same_v<T, ir::SetCanvas>) {
                return Intent{SetCanvas{value.width, value.height}};
            } else if constexpr (std::is_same_v<T, ir::Init>) {
                return Intent{Init{value.width, value.height}};
            } else if constexpr (std::is_same_v<T, ir::Show>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{Show{*node}}} : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::ShowChildren>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{ShowChildren{*node}}}
                            : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::HasChanged>) {
                const std::optional<NodeRef> node = backend_ref(value.node);
                return node ? std::optional<Intent>{Intent{HasChanged{*node}}}
                            : std::nullopt;
            } else if constexpr (std::is_same_v<T, ir::ShowHistory>) {
                return Intent{ShowHistory{value.limit}};
            } else if constexpr (std::is_same_v<T, ir::Read>) {
                return Intent{Read{value.path}};
            } else if constexpr (std::is_same_v<T, ir::Save>) {
                return Intent{Save{value.path}};
            } else if constexpr (std::is_same_v<T, ir::ListDirectory>) {
                return Intent{ListDirectory{}};
            } else {
                return std::nullopt;
            }
        },
        operation);
}

Result Interpreter::dispatch(const ir::Operation& operation) {
    if (ir::operation_level(operation) == ir::Level::File ||
        std::holds_alternative<ir::Undo>(operation) ||
        std::holds_alternative<ir::Redo>(operation) ||
        std::holds_alternative<ir::Checkout>(operation)) {
        const std::optional<Intent> intent = translate_operation(operation);
        if (!intent) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "invalid-operation",
                                      "operation could not be translated to backend work"}};
        }
        return from_backend(planner_.dispatch(*intent));
    }

    if (planner_.transaction_open()) {
        FlowSession flow{*this, ir::operation_access(operation) != ir::Access::Read};
        return dispatch_in_transaction(operation, flow);
    }

    if (ir::operation_access(operation) == ir::Access::Read) {
        return execute_read(operation);
    }

    if (!planner_.has_document()) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "no-document",
                                  "no document. use 'init' or 'read' first"}};
    }

    planner_.begin_transaction();
    FlowSession flow{*this, true};
    Result result{ir::ResultKind::Unknown,
                  ir::Failure{"", "internal", "operation did not run"}};
    try {
        result = dispatch_in_transaction(operation, flow);
    } catch (const std::exception& error) {
        planner_.rollback_transaction();
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "exception", error.what()}};
    } catch (...) {
        planner_.rollback_transaction();
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "exception", "operation failed"}};
    }
    if (!result.ok() || flow.writes == 0) {
        planner_.rollback_transaction();
        return result;
    }

    ir::Report report;
    if (const auto* value = std::get_if<ir::Report>(&result.result)) {
        report = *value;
    }
    std::string summary = report.summary;
    if (summary.empty()) summary = report.operation;
    if (summary.empty()) summary = "operation changes";

    try {
        if (flow.only_event) {
            planner_.commit_transaction(*flow.only_event, flow.steps);
        } else {
            planner_.commit_transaction(
                event::PluginTransaction{summary, flow.steps}, flow.steps);
        }
    } catch (const std::exception& error) {
        planner_.rollback_transaction();
        return Result{ir::ResultKind::Change,
                      ir::Failure{"", "commit", error.what()}};
    }
    return result;
}

Result Interpreter::query(const ir::Operation& operation) {
    if (ir::operation_access(operation) != ir::Access::Read) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "not-a-query", "the operation writes the document"}};
    }
    return dispatch(operation);
}

Result Interpreter::dispatch_in_transaction(const ir::Operation& operation,
                                            FlowSession& flow) {
    flow.steps += 1;
    if (ir::operation_level(operation) == ir::Level::File) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "nested-file-operation",
                                  "file operations cannot run inside a tree transaction"}};
    }
    if (std::holds_alternative<ir::Undo>(operation) ||
        std::holds_alternative<ir::Redo>(operation) ||
        std::holds_alternative<ir::Checkout>(operation)) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "nested-history-operation",
                                  "history operations cannot run inside a tree transaction"}};
    }

    const ir::OperationKind kind = ir::operation_kind(operation);
    if (kind == ir::OperationKind::ShowNode ||
        kind == ir::OperationKind::HasChanged ||
        kind == ir::OperationKind::Brief ||
        kind == ir::OperationKind::ReadProperty ||
        kind == ir::OperationKind::WriteProperty ||
        kind == ir::OperationKind::CreateNode) {
        return dispatch_primitive(operation, flow);
    }
    return dispatch_typed(operation, flow);
}

Result Interpreter::dispatch_typed(const ir::Operation& operation,
                                   FlowSession& flow) {
    std::optional<ir::Entity> target;
    std::optional<ir::Entity> parent;
    ir::TypeId target_type;
    ir::EntityRef target_ref;
    if (const auto* group = std::get_if<ir::Group>(&operation)) {
        const ProjectionIndex index = build_index();
        for (const ir::EntityRef& node : group->nodes) {
            if (!visible_node(index, node)) {
                return Result{ir::ResultKind::Unknown,
                              ir::Failure{"", "missing-entity",
                                          "no such shape: " +
                                              quote_if_needed(node.id)}};
            }
        }
        target_type = "svg:g";
    } else {
        if (const auto* add = std::get_if<ir::AddTo>(&operation)) {
            target_ref = add->parent;
        } else {
            std::visit(
                [&target_ref](const auto& value) {
                    if constexpr (requires { value.node; }) {
                        target_ref = value.node;
                    }
                },
                operation);
        }
        const std::optional<Id> anchor = resolve_entity(target_ref);
        if (!anchor) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "missing-entity",
                                      "no such shape: " +
                                          quote_if_needed(target_ref.id)}};
        }
        target = entity_for(*anchor);
        if (!target) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "missing-entity",
                                      "no such shape: " +
                                          quote_if_needed(target_ref.id)}};
        }
        parent = parent_entity(build_index(), *anchor);
        if (const auto* add = std::get_if<ir::AddTo>(&operation)) {
            if (!visible_node(build_index(), add->node)) {
                return Result{ir::ResultKind::Unknown,
                              ir::Failure{"", "missing-entity",
                                          "no such shape: " +
                                              quote_if_needed(add->node.id)}};
            }
        }
        target_type = target->type;
        if (target->id.empty()) {
            target->id = target_ref.id.empty() ? std::string{"svg"}
                                               : target_ref.id;
        }
    }

    const auto located = handlers_by_type_.find(target_type);
    if (located == handlers_by_type_.end()) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{target_type, "unsupported-operation",
                                  "no operation plugin for type " + target_type}};
    }
    const TypeHandlers& handlers = located->second;
    const ir::OperationKind kind = ir::operation_kind(operation);
    const auto found = handlers.operations.find(kind);
    if (found == handlers.operations.end()) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{handlers.plugin_id, "unsupported-operation",
                        "type " + target_type + " does not support " +
                            std::string{operation_name(kind)}}};
    }

    IntentSession intents{*this, flow};
    try {
        Result result = found->second(kind, operation,
                                      TargetContext{target_type, target, parent},
                                      intents);
        if (intents.has_failure()) return intents.failure();
        return result;
    } catch (const std::exception& error) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{handlers.plugin_id, "exception", error.what()}};
    } catch (...) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{handlers.plugin_id, "exception",
                                  "operation translation failed"}};
    }
}

Result Interpreter::dispatch_primitive(const ir::Operation& operation,
                                       FlowSession& flow) {
    if (const auto* show = std::get_if<ir::Show>(&operation)) {
        if (!planner_.has_document()) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "no-document",
                                      "no document. use 'init' or 'read' first"}};
        }
        const std::optional<Id> node =
            show->raw ? resolve_raw_entity(show->node)
                      : resolve_entity(show->node, flow.allow_hidden());
        if (!node) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "missing-entity",
                                      "no such shape: " +
                                          quote_if_needed(show->node.id)}};
        }
        const std::optional<NodeView> shown = backend_node(*node);
        if (!shown) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "internal",
                                      "backend did not return the shown node"}};
        }
        return Result{
            ir::ResultKind::View,
            ir::View{show->raw ? project_raw_show(shown->node)
                               : project_show(shown->node)}};
    }
    if (const auto* brief = std::get_if<ir::Brief>(&operation)) {
        if (!planner_.has_document()) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "no-document",
                                      "no document. use 'init' or 'read' first"}};
        }
        const std::optional<Id> node =
            brief->raw ? resolve_raw_entity(brief->node)
                       : resolve_entity(brief->node, flow.allow_hidden());
        if (!node) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "missing-entity",
                                      "no such shape: " +
                                          quote_if_needed(brief->node.id)}};
        }
        return Result{
            ir::ResultKind::View,
            ir::View{ir::BriefView{
                brief->node, project_brief(*node, brief->raw)}}};
    }
    if (const auto* read = std::get_if<ir::ReadProperty>(&operation)) {
        return dispatch_primitive_property(read->property, flow);
    }
    if (const auto* write = std::get_if<ir::WriteProperty>(&operation)) {
        return dispatch_write_property(*write, flow);
    }

    return dispatch_core(operation, flow);
}

Result Interpreter::dispatch_core(const ir::Operation& operation,
                                  FlowSession& flow) {
    const std::optional<Intent> intent = translate_operation(operation);
    if (!intent) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "invalid-operation",
                                  "operation could not be translated to backend work"}};
    }
    return dispatch_intent(*intent, flow,
                           ir::operation_access(operation) != ir::Access::Read,
                           flow.allow_hidden());
}

Result Interpreter::execute_read(const ir::Operation& operation) {
    if (const auto* show = std::get_if<ir::Show>(&operation)) {
        if (!planner_.has_document()) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "no-document",
                                      "no document. use 'init' or 'read' first"}};
        }
        const std::optional<Id> node =
            show->raw ? resolve_raw_entity(show->node)
                      : resolve_entity(show->node);
        if (!node) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "missing-entity",
                                      "no such shape: " +
                                          quote_if_needed(show->node.id)}};
        }
        const std::optional<NodeView> shown = backend_node(*node);
        if (!shown) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "internal",
                                      "backend did not return the shown node"}};
        }
        return Result{
            ir::ResultKind::View,
            ir::View{show->raw ? project_raw_show(shown->node)
                               : project_show(shown->node)}};
    }
    if (const auto* brief = std::get_if<ir::Brief>(&operation)) {
        if (!planner_.has_document()) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "no-document",
                                      "no document. use 'init' or 'read' first"}};
        }
        const std::optional<Id> node =
            brief->raw ? resolve_raw_entity(brief->node)
                       : resolve_entity(brief->node);
        if (!node) {
            return Result{ir::ResultKind::Unknown,
                          ir::Failure{"", "missing-entity",
                                      "no such shape: " +
                                          quote_if_needed(brief->node.id)}};
        }
        return Result{
            ir::ResultKind::View,
            ir::View{ir::BriefView{
                brief->node, project_brief(*node, brief->raw)}}};
    }
    if (const auto* property = std::get_if<ir::ReadProperty>(&operation)) {
        return dispatch_read_property(property->property);
    }
    const std::optional<Intent> intent = translate_operation(operation);
    if (!intent) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "invalid-operation",
                                  "operation is not a read operation"}};
    }
    if (const auto* children = std::get_if<ir::ShowChildren>(&operation)) {
        const Outcome outcome = planner_.dispatch(*intent);
        if (!outcome.ok()) return from_backend(outcome);
        return Result{
            ir::ResultKind::View,
            ir::View{children->raw
                         ? project_raw_children(
                               std::get<ChildrenView>(outcome.view()).parent)
                         : project_children(
                               std::get<ChildrenView>(outcome.view()).parent)}};
    }
    return from_backend(planner_.dispatch(*intent));
}

CommandResult Interpreter::invoke_command(UserCommandHandler handler,
                                          ParsedCommandView command) {
    return std::visit(
        [this, command](const auto& callback) -> CommandResult {
            using T = std::remove_cvref_t<decltype(callback)>;
            try {
                if constexpr (std::is_same_v<T, UserReadFn>) {
                    ReadSession flow{*this};
                    return callback(command, flow);
                } else if constexpr (std::is_same_v<T, UserOneShotFn>) {
                    const std::expected<ir::Operation, ir::Failure> operation =
                        callback(command);
                    if (!operation) {
                        return ir::Result{operation.error().kind,
                                          ir::Failure{operation.error()}};
                    }
                    return dispatch(*operation);
                } else {
                    if (planner_.transaction_open()) {
                        return ir::Result{
                            ir::ResultKind::Unknown,
                            ir::Failure{"", "nested-command",
                                        "a write command cannot start a transaction"}};
                    }
                    if (!planner_.has_document()) {
                        return ir::Result{
                            ir::ResultKind::Unknown,
                            ir::Failure{"", "no-document",
                                        "no document. use 'init' or 'read' first"}};
                    }

                    planner_.begin_transaction();
                    FlowSession flow{*this, true, true};
                    CommandResult result = callback(command, flow);
                    const auto* value = std::get_if<ir::Result>(&result);
                    if ((value != nullptr && !value->ok()) || flow.writes == 0) {
                        planner_.rollback_transaction();
                        return result;
                    }

                    std::string summary = "command changes";
                    if (value != nullptr) {
                        if (const auto* report =
                                std::get_if<ir::Report>(&value->result)) {
                            if (!report->summary.empty()) summary = report->summary;
                            else if (!report->operation.empty()) {
                                summary = report->operation;
                            }
                        }
                    }
                    try {
                        if (flow.only_event) {
                            planner_.commit_transaction(*flow.only_event,
                                                        flow.steps);
                        } else {
                            planner_.commit_transaction(
                                event::PluginTransaction{summary, flow.steps},
                                flow.steps);
                        }
                    } catch (const std::exception& error) {
                        planner_.rollback_transaction();
                        return ir::Result{
                            ir::ResultKind::Change,
                            ir::Failure{"", "commit", error.what()}};
                    }
                    return result;
                }
            } catch (const std::exception& error) {
                if (planner_.transaction_open()) {
                    planner_.rollback_transaction();
                }
                return ir::Result{
                    ir::ResultKind::Unknown,
                    ir::Failure{"", "exception", error.what()}};
            } catch (...) {
                if (planner_.transaction_open()) {
                    planner_.rollback_transaction();
                }
                return ir::Result{
                    ir::ResultKind::Unknown,
                    ir::Failure{"", "exception", "command failed"}};
            }
        },
        handler);
}

bool Interpreter::has_operation_handler(ir::TypeId type,
                                        ir::OperationKind kind) const {
    const auto found = handlers_by_type_.find(type);
    return found != handlers_by_type_.end() &&
           found->second.operations.contains(kind);
}

Result Interpreter::dispatch_primitive_property(const ir::PropertyRef& property,
                                                FlowSession& flow) {
    const std::optional<Id> node =
        flow.allow_hidden()
            ? direct_node(property.node)
            : visible_node(build_index(), ir::EntityRef::named(property.node));
    if (!node) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "missing-entity",
                                  "no such shape: " + quote_if_needed(property.node)}};
    }
    return Result{ir::ResultKind::View,
                  ir::View{ir::PropertyView{
                      property, standard_property(*node, property.name)}}};
}

Result Interpreter::dispatch_write_property(const ir::WriteProperty& property,
                                            FlowSession& flow) {
    const std::optional<Id> node =
        flow.allow_hidden()
            ? direct_node(property.property.node)
            : visible_node(build_index(),
                           ir::EntityRef::named(property.property.node));
    if (!node) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "missing-entity",
                                  "no such shape: " +
                                      quote_if_needed(property.property.node)}};
    }
    return dispatch_intent(
        Intent{SetField{NodeRef{HandleRef{*node}}, property.property.name,
                        field_value(property.value)}},
        flow, true, flow.allow_hidden());
}

std::optional<ir::Entity> Interpreter::target_entity(const ir::EntityRef& reference,
                                                     bool include_hidden) {
    const std::optional<Id> anchor = resolve_entity(reference, include_hidden);
    if (!anchor) return std::nullopt;
    return entity_for(*anchor);
}

Result Interpreter::dispatch_intent(const Intent& intent, FlowSession& flow,
                                    bool counts_as_write, bool allow_hidden) {
    if (!allow_hidden) {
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
    }

    const Outcome outcome = planner_.dispatch_staged(intent);
    if (!outcome.ok() || !counts_as_write || !flow.writable()) {
        return from_backend(outcome);
    }
    flow.writes += 1;
    if (const auto* event = std::get_if<Event>(&outcome.result)) {
        if (std::optional<event::EditEvent> edit = edit_event_of(*event)) {
            if (flow.writes > 1) {
                flow.only_event.reset();
            } else {
                flow.only_event = std::move(*edit);
            }
        }
    }
    return from_backend(outcome);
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
    if (std::holds_alternative<ChildrenView>(view)) {
        return Result{kind,
                      ir::View{project_children(std::get<ChildrenView>(view).parent)}};
    }
    if (std::holds_alternative<NodeView>(view)) {
        return Result{kind, project_show(std::get<NodeView>(view).node)};
    }
    if (std::holds_alternative<HistoryView>(view)) {
        return Result{kind, translate_history(std::get<HistoryView>(view))};
    }
    if (std::holds_alternative<ChangeView>(view)) {
        const ChangeView& change = std::get<ChangeView>(view);
        const ir::EntityRef node = std::visit(
            [](const NodeRef& reference) -> ir::EntityRef {
                if (std::holds_alternative<RootRef>(reference)) {
                    return ir::EntityRef::root();
                }
                if (const auto* id = std::get_if<SvgIdRef>(&reference)) {
                    return ir::EntityRef::named(id->name);
                }
                return ir::EntityRef::named(
                    "#" + std::to_string(std::get<HandleRef>(reference).id));
            },
            change.node);
        return Result{kind, ir::View{ir::ChangeView{node, change.changed}}};
    }
    if (std::holds_alternative<DirectoryView>(view)) {
        const DirectoryView& directory = std::get<DirectoryView>(view);
        ir::DirectoryView projected{directory.path, {}};
        projected.entries.reserve(directory.entries.size());
        for (const DirectoryEntryView& entry : directory.entries) {
            ir::DirectoryKind entry_kind = ir::DirectoryKind::Other;
            if (entry.kind == DirectoryEntryKind::Directory) {
                entry_kind = ir::DirectoryKind::Directory;
            } else if (entry.kind == DirectoryEntryKind::File) {
                entry_kind = ir::DirectoryKind::File;
            }
            projected.entries.push_back(ir::DirectoryEntry{entry.name, entry_kind});
        }
        return Result{kind, ir::View{std::move(projected)}};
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
    const std::optional<Node> payload = planner_.node(node);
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
    entity.transform = planner_.transform(node);
    entity.text = text_of(planner_, node);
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
                    properties.push_back(ir::Property{"points", specific.points});
                }
            },
            shape.specific);
    } else if (std::holds_alternative<Container>(element.data)) {
        const Container& container = std::get<Container>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); }, container.specific)};
        entity.type = "svg:" + entity.display_name;
        if (std::holds_alternative<Container::SVG>(container.specific)) {
            const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
            if (!canvas.xmlns.empty() && canvas.xmlns != Container::SVG::default_xmlns) {
                entity.properties.push_back(ir::Property{"xmlns", canvas.xmlns});
            }
            if (const std::optional<LengthPercentage> width =
                    present_length_percentage(canvas.width)) {
                entity.properties.push_back(ir::Property{"width", *width});
            }
            if (const std::optional<LengthPercentage> height =
                    present_length_percentage(canvas.height)) {
                entity.properties.push_back(ir::Property{"height", *height});
            }
            if (canvas.view_box) {
                entity.properties.push_back(ir::Property{"viewBox", *canvas.view_box});
            }
        }
    } else {
        const Text& text = std::get<Text>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); }, text.specific)};
        entity.type = "svg:" + entity.display_name;
        if (const std::optional<LengthPercentage> x =
                present_length_percentage(text.common.x)) {
            entity.properties.push_back(ir::Property{"x", *x});
        }
        if (const std::optional<LengthPercentage> y =
                present_length_percentage(text.common.y)) {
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
            entity.properties.push_back(
                ir::Property{"text-anchor", *text.common.text_anchor});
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

std::optional<ir::Value> Interpreter::standard_property(Id node, std::string_view name) {
    if (name == "transform") return standard_projection(node).transform;
    if (name == "text" || name == "content") {
        return standard_projection(node).text;
    }
    const ir::Entity entity = standard_projection(node);
    std::unordered_map<std::string_view, const ir::Value*> properties;
    properties.reserve(entity.properties.size());
    for (const ir::Property& property : entity.properties) {
        properties.try_emplace(property.name, &property.value);
    }
    const auto property = properties.find(name);
    if (property == properties.end()) return std::nullopt;
    return *property->second;
}

ir::Entity Interpreter::project_node(Id node) {
    ProjectorFlow session{*this};
    const ir::Entity standard = standard_projection(node);
    for (const DataRegistration& registration : data_) {
        try {
            if (std::optional<ProjectedEntity> projected =
                    registration.project(ir::EntityRef::named(standard.id), session)) {
                if (ir::validate_entity(registration.descriptor, projected->entity)) {
                    continue;
                }
                return std::move(projected->entity);
            }
        } catch (...) {
            continue;
        }
    }
    return standard;
}

std::generator<std::string> Interpreter::brief_fragments(
    const ir::Entity& entity) {
    // The core always contributes a name. Plugins decorate that name with their own
    // fields or tags in registration order.
    co_yield ir::entity_name(entity);

    ProjectorFlow session{*this};
    for (const BriefRegistration& registration : briefs_) {
        if ((!registration.type_id.empty() &&
             registration.type_id != entity.type) ||
            registration.generate == nullptr) {
            continue;
        }
        try {
            for (std::string fragment : registration.generate(entity, session)) {
                co_yield std::move(fragment);
            }
        } catch (...) {
            // A display extension must not make the document unreadable.
        }
    }
}

std::string Interpreter::project_brief(Id node, bool raw) {
    const std::optional<NodeView> shown = backend_node(node);
    if (!shown) return {};

    const ir::Entity entity =
        raw ? standard_projection(node) : project_node(node);
    std::string text;
    for (std::string fragment : brief_fragments(entity)) {
        const std::size_t first = fragment.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        const std::size_t last = fragment.find_last_not_of(" \t\r\n");
        fragment = fragment.substr(first, last - first + 1);
        if (!text.empty()) text.push_back(' ');
        text += fragment;
    }
    return text;
}

std::optional<ir::Entity> Interpreter::entity_for(Id node) {
    const std::optional<Node> payload = planner_.node(node);
    if (!payload || !std::holds_alternative<SVGNode>(*payload)) return std::nullopt;
    return project_node(node);
}

Interpreter::ProjectionIndex Interpreter::build_index() {
    ProjectionIndex index;
    ProjectorFlow session{*this};
    std::vector<Id> stack;
    if (planner_.has_document()) stack.push_back(planner_.root());
    while (!stack.empty()) {
        const Id node = stack.back();
        stack.pop_back();
        const std::optional<Node> payload = planner_.node(node);
        if (!payload || !std::holds_alternative<SVGNode>(*payload)) continue;

        ir::Entity entity = standard_projection(node);
        std::vector<Id> hidden;
        for (const DataRegistration& registration : data_) {
            try {
                if (std::optional<ProjectedEntity> projected =
                        registration.project(ir::EntityRef::named(entity.id), session)) {
                    if (ir::validate_entity(registration.descriptor, projected->entity)) {
                        continue;
                    }
                    entity = std::move(projected->entity);
                    for (const ir::EntityId& id : projected->hidden) {
                        const std::optional<Id> child = direct_node(id);
                        if (child && planner_.parent(*child) == node) {
                            hidden.push_back(*child);
                        }
                    }
                    break;
                }
            } catch (...) {
                continue;
            }
        }
        index.nodes.push_back(IndexedEntity{node, std::move(entity), false});
        for (const Id child : hidden) index.hidden.push_back(child);
        for (const Id child : backend_children(node)) stack.push_back(child);
    }
    index.by_node.reserve(index.nodes.size());
    index.by_id.reserve(index.nodes.size());
    for (std::size_t position = 0; position < index.nodes.size(); ++position) {
        const IndexedEntity& entry = index.nodes[position];
        index.by_node.emplace(entry.node, position);
        index.by_id.emplace(entry.entity.id, position);
    }
    std::unordered_set<Id> hidden_nodes(index.hidden.begin(), index.hidden.end());
    for (IndexedEntity& entry : index.nodes) {
        std::optional<Id> current = entry.node;
        while (current) {
            if (hidden_nodes.contains(*current)) {
                entry.hidden = true;
                break;
            }
            current = planner_.parent(*current);
        }
    }
    return index;
}

std::optional<ir::Entity> Interpreter::parent_entity(const ProjectionIndex& index, Id node) {
    const std::optional<Id> parent = planner_.parent(node);
    if (!parent) return std::nullopt;
    const auto entry = index.by_node.find(*parent);
    if (entry == index.by_node.end() || index.nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return index.nodes[entry->second].entity;
}

ir::NodeView Interpreter::project_show(Id node) {
    const ProjectionIndex index = build_index();
    ir::NodeView view;
    view.entity = project_node(node);
    view.parent = parent_entity(index, node);
    return view;
}

ir::NodeView Interpreter::project_raw_show(Id node) {
    ir::NodeView view;
    view.entity = standard_projection(node);
    if (const std::optional<Id> parent = planner_.parent(node)) {
        view.parent = standard_projection(*parent);
    }
    return view;
}

ir::ChildrenView Interpreter::project_children(Id node) {
    ir::ChildrenView view;
    view.parent = project_node(node);
    const ProjectionIndex index = build_index();
    for (const Id child : backend_children(node)) {
        const auto entry = index.by_node.find(child);
        if (entry != index.by_node.end() &&
            !index.nodes[entry->second].hidden) {
            view.children.push_back(index.nodes[entry->second].entity);
        }
    }
    return view;
}

ir::ChildrenView Interpreter::project_raw_children(Id node) {
    ir::ChildrenView view;
    view.parent = standard_projection(node);
    for (const Id child : backend_children(node)) {
        const std::optional<Node> payload = planner_.node(child);
        if (payload && std::holds_alternative<SVGNode>(*payload)) {
            view.children.push_back(standard_projection(child));
        }
    }
    return view;
}

std::optional<Id> Interpreter::visible_node(const ProjectionIndex& index,
                                            const ir::EntityRef& reference) {
    if (reference.is_root()) {
        return planner_.has_document() ? std::optional<Id>{planner_.root()} : std::nullopt;
    }
    if (reference.id == "svg" && planner_.has_document()) {
        return planner_.root();
    }
    const auto entry = index.by_id.find(reference.id);
    if (entry == index.by_id.end() || index.nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return index.nodes[entry->second].node;
}

Result Interpreter::ReadSession::execute(const ir::Operation& operation) {
    if (ir::operation_access(operation) != ir::Access::Read) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "write-in-read-flow",
                                  "a read-only command cannot write the document"}};
    }
    return interpreter_.execute_read(operation);
}

Result Interpreter::FlowSession::execute(const ir::Operation& operation) {
    if (depth >= 256) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "flow-recursion",
                                  "transaction flow exceeded its nesting limit"}};
    }
    if (!writable_ && ir::operation_access(operation) != ir::Access::Read) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "write-in-read-flow",
                                  "a read-only flow cannot write the document"}};
    }
    ++depth;
    Result result = interpreter_.dispatch_in_transaction(operation, *this);
    --depth;
    return result;
}

Outcome Interpreter::ProjectorFlow::execute(const ReadIntent& intent) {
    return std::visit(
        [this](const auto& value) {
            return interpreter_.planner_.dispatch(Intent{value});
        },
        intent);
}

Outcome Interpreter::IntentSession::execute(const ReadIntent& intent) {
    return std::visit(
        [this](const auto& value) {
            return interpreter_.planner_.dispatch(Intent{value});
        },
        intent);
}

Outcome Interpreter::IntentSession::execute(const TreeIntent& intent) {
    Outcome outcome = std::visit(
        [this](const auto& value) {
            return interpreter_.planner_.dispatch_staged(Intent{value});
        },
        intent);
    if (!outcome.ok()) {
        has_failure_ = true;
        failure_ = interpreter_.from_backend(outcome);
        return outcome;
    }

    last_result_ = interpreter_.from_backend(outcome);
    flow_.writes += 1;
    if (flow_.writes == 1) {
        flow_.only_event.reset();
        if (const auto* event = std::get_if<Event>(&outcome.result)) {
            if (std::optional<event::EditEvent> edit = edit_event_of(*event)) {
                flow_.only_event = std::move(*edit);
            }
        }
    } else {
        flow_.only_event.reset();
    }
    return outcome;
}

Result Interpreter::dispatch_read_property(const ir::PropertyRef& property) {
    const std::optional<Id> node =
        visible_node(build_index(), ir::EntityRef::named(property.node));
    if (!node) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "missing-entity",
                                  "no such shape: " + quote_if_needed(property.node)}};
    }
    return Result{ir::ResultKind::View,
                  ir::View{ir::PropertyView{
                      property, standard_property(*node, property.name)}}};
}

}  // namespace svg_editor::interpreter
