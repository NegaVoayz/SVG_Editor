#include "Interpreter.hh"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "Document.hh"
#include "ElementName.hh"
#include "Exhaustive.hh"

namespace svg_editor::interpreter {

namespace {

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

void add_length(std::vector<ir::Property>& properties, std::string name, LengthPercentage value) {
    properties.push_back(ir::Property{std::move(name), value});
}

void add_paint(std::vector<ir::Property>& properties, std::string name, const std::optional<Paint>& value) {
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
        std::string unit = w.unit == Length::Unit::UserUnit
                               ? " user units"
                               : " " + std::string{unit_text(w.unit)};
        return number_text(w.value) + " x " + number_text(h.value) + unit;
    }
    return canvas_side(canvas.width) + " x " + canvas_side(canvas.height);
}

ir::Entity standard_entity(const Document& document, Id node, const Node& payload) {
    const SVGNode& element = std::get<SVGNode>(payload);
    ir::Entity entity;
    entity.id = element.identity_attr.id;
    entity.transform = document.transform(node);
    entity.text = text_of(document, node);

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
                    properties.push_back(ir::Property{"points", points_text(specific.points, false)});
                }
            },
            shape.specific);
    } else if (std::holds_alternative<Container>(element.data)) {
        const Container& container = std::get<Container>(element.data);
        entity.display_name = std::string{std::visit(
            [](const auto& specific) { return element_name(specific); }, container.specific)};
        entity.type = "svg:" + entity.display_name;
        if (std::holds_alternative<Container::Group>(container.specific)) {
            const std::string& data_kind = std::get<Container::Group>(container.specific).data_kind;
            if (!data_kind.empty()) entity.properties.push_back(ir::Property{"data-kind", data_kind});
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
        const std::optional<LengthPercentage> x = present_length_percentage(text.common.x);
        const std::optional<LengthPercentage> y = present_length_percentage(text.common.y);
        if (x && y) entity.properties.push_back(ir::Property{"", "(" + to_text(*x) + "," + to_text(*y) + ")"});
        else if (x) entity.properties.push_back(ir::Property{"x", *x});
        else if (y) entity.properties.push_back(ir::Property{"y", *y});
        if (const std::optional<LengthPercentage> dx = present_length_percentage(text.common.dx)) {
            entity.properties.push_back(ir::Property{"dx", *dx});
        }
        if (const std::optional<LengthPercentage> dy = present_length_percentage(text.common.dy)) {
            entity.properties.push_back(ir::Property{"dy", *dy});
        }
        if (text.common.text_anchor) {
            entity.properties.push_back(
                ir::Property{"text-anchor", std::string{text_anchor_text(*text.common.text_anchor)}});
        }
        if (const std::optional<LengthPercentage> font = present_length_percentage(text.common.font_size)) {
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
        entity.properties.push_back(ir::Property{"opacity", static_cast<double>(*element.paint_attr.opacity)});
    }
    return entity;
}

}  // namespace

Interpreter::Interpreter(Document& document, Planner& planner) : document_(document), planner_(planner) {}

void Interpreter::merge(DataPluginSet& staged, const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        warnings_.push_back(source + ": " + warning);
    }
    for (const DataRegistration& registration : staged.registrations()) {
        const bool duplicate = std::any_of(data_.begin(), data_.end(), [&](const DataRegistration& existing) {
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
        const bool duplicate = std::any_of(
            operations_.begin(), operations_.end(), [&](const OperationRegistration& existing) {
                return existing.type_id == registration.type_id;
            });
        if (duplicate) {
            warnings_.push_back(source + ": duplicate operation interpreter for '" +
                                registration.type_id + "'; keeping the first");
            continue;
        }
        operations_.push_back(registration);
    }
    if (staged.create_box() != nullptr) {
        if (create_box_ != nullptr) {
            warnings_.push_back(source + ": duplicate create-box operation; keeping the first");
        } else {
            create_box_ = staged.create_box();
        }
    }
}

bool Interpreter::has_create_box() const { return create_box_ != nullptr; }

bool Interpreter::has_type(std::string_view type_id) const {
    return std::any_of(data_.begin(), data_.end(), [&](const DataRegistration& registration) {
        return registration.descriptor.id == type_id;
    });
}

Result Interpreter::dispatch(const operation::Operation& operation) {
    return std::visit(
        [this](const auto& value) -> Result {
            using T = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Intent>) {
                return dispatch_intent(value);
            } else if constexpr (std::is_same_v<T, operation::CreateBox>) {
                return dispatch_create_box(value);
            } else {
                return Result{Kind::Unknown,
                              ir::Failure{"", "unknown-operation",
                                          "unknown plugin operation: " + value.id}};
            }
        },
        operation);
}

Result Interpreter::dispatch_create_box(const operation::CreateBox& intent) {
    if (!document_.has_document()) return Result{Kind::Change, Refusal{fault::NoDocument{}}};
    if (create_box_ == nullptr) {
        return Result{Kind::Change,
                      ir::Failure{"svg-editor.box", "plugin-unavailable",
                                  "box support is not loaded (is the plugin loaded?)"}};
    }
    Session session{*this};
    try {
        return from_backend(create_box_(intent, session));
    } catch (const std::exception& error) {
        return Result{Kind::Change,
                      ir::Failure{"svg-editor.box", "exception", error.what()}};
    } catch (...) {
        return Result{Kind::Change,
                      ir::Failure{"svg-editor.box", "exception", "box operation failed"}};
    }
}

Result Interpreter::dispatch_intent(const Intent& intent) {
    const ProjectionIndex visibility = build_index();
    if (const std::optional<NodeRef> target = primary_target(intent)) {
        if (std::holds_alternative<SvgIdRef>(*target)) {
            const std::string& id = std::get<SvgIdRef>(*target).name;
            for (const IndexedEntity& entry : visibility.nodes) {
                if (entry.hidden && entry.entity.id == id) {
                    return Result{Kind::Unknown, Refusal{fault::MissingShape{*target}}};
                }
            }
        }
    }

    Session session{*this};
    for (const OperationRegistration& registration : operations_) {
        try {
            if (std::optional<Outcome> intercepted = registration.intercept(intent, session)) {
                return from_backend(*intercepted);
            }
        } catch (const std::exception& error) {
            return Result{Kind::Unknown,
                          ir::Failure{registration.plugin_id, "exception", error.what()}};
        } catch (...) {
            return Result{Kind::Unknown,
                          ir::Failure{registration.plugin_id, "exception", "interpreter failed"}};
        }
    }
    return from_backend(planner_.dispatch(intent));
}

Result Interpreter::from_backend(const Outcome& outcome) {
    if (std::holds_alternative<Refusal>(outcome.result)) {
        return Result{outcome.kind, std::get<Refusal>(outcome.result)};
    }
    if (std::holds_alternative<Event>(outcome.result)) {
        return Result{outcome.kind, std::get<Event>(outcome.result)};
    }

    const View& view = outcome.view();
    if (std::holds_alternative<TreeView>(view)) {
        return Result{outcome.kind, project_tree()};
    }
    if (std::holds_alternative<NodeView>(view)) {
        const Id node = std::get<NodeView>(view).node;
        return Result{outcome.kind, project_show(node)};
    }
    if (std::holds_alternative<HistoryView>(view)) {
        return Result{outcome.kind, std::get<HistoryView>(view)};
    }
    if (std::holds_alternative<ZoomView>(view)) {
        return Result{outcome.kind, std::get<ZoomView>(view)};
    }
    if (std::holds_alternative<PluginText>(view)) {
        return Result{outcome.kind, std::get<PluginText>(view)};
    }
    return Result{outcome.kind, ir::Failure{"", "internal", "unexpected backend view"}};
}

ir::Entity Interpreter::standard_projection(Id node) {
    const std::optional<Node> payload = document_.node(node);
    if (!payload) return {};
    if (std::holds_alternative<SVGNode>(*payload)) {
        return standard_entity(document_, node, *payload);
    }
    ir::Entity entity;
    entity.type = "svg:text-node";
    entity.display_name = "text-node";
    entity.text = std::get<PlainText>(*payload).content;
    return entity;
}

ir::Entity Interpreter::project_node(Id node) {
    Session session{*this};
    for (const DataRegistration& registration : data_) {
        try {
            if (std::optional<ProjectedEntity> projected = registration.project(node, session)) {
                return std::move(projected->entity);
            }
        } catch (const std::exception&) {
            continue;
        } catch (...) {
            continue;
        }
    }
    return standard_projection(node);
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
                if (std::optional<ProjectedEntity> projected = registration.project(node, session)) {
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
        for (auto child = children.rbegin(); child != children.rend(); ++child) stack.push_back(*child);
    }

    for (IndexedEntity& entry : index.nodes) {
        entry.hidden = std::find(index.hidden.begin(), index.hidden.end(), entry.node) != index.hidden.end();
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

ir::TreeView Interpreter::project_tree() {
    ir::TreeView view;
    const ProjectionIndex index = build_index();
    if (!document_.has_document()) return view;

    std::function<void(Id, std::size_t, bool)> append = [&](Id node, std::size_t depth, bool last) {
        const auto entry = std::find_if(index.nodes.begin(), index.nodes.end(),
                                        [node](const IndexedEntity& item) { return item.node == node; });
        if (entry == index.nodes.end() || entry->hidden) return;

        std::vector<Id> visible_children;
        for (const Id child : document_.children(node)) {
            if (std::none_of(index.nodes.begin(), index.nodes.end(), [&](const IndexedEntity& item) {
                    return item.node == child && item.hidden;
                })) {
                visible_children.push_back(child);
            }
        }
        view.rows.push_back(ir::TreeRow{depth, last, entry->entity});
        for (std::size_t position = 0; position < visible_children.size(); ++position) {
            append(visible_children[position], depth + 1, position + 1 == visible_children.size());
        }
    };
    append(document_.root(), 0, true);
    return view;
}

ir::NodeView Interpreter::project_show(Id node) {
    const ProjectionIndex index = build_index();
    ir::NodeView view;
    view.entity = project_node(node);
    view.parent = parent_entity(index, node);
    return view;
}

std::optional<Id> Interpreter::visible_node(const ProjectionIndex& index, const NodeRef& reference) {
    if (std::holds_alternative<RootRef>(reference)) {
        return document_.has_document() ? std::optional<Id>{document_.root()} : std::nullopt;
    }
    if (std::holds_alternative<HandleRef>(reference)) {
        return std::nullopt;
    }
    const std::string& name = std::get<SvgIdRef>(reference).name;
    for (const IndexedEntity& entry : index.nodes) {
        if (!entry.hidden && entry.entity.id == name) return entry.node;
    }
    return std::nullopt;
}

bool Interpreter::Session::has_document() const { return interpreter_.document_.has_document(); }
Id Interpreter::Session::root() const { return interpreter_.document_.root(); }
std::optional<Node> Interpreter::Session::node(Id id) const { return interpreter_.document_.node(id); }
bool Interpreter::Session::has_node(Id id) const { return interpreter_.document_.has_node(id); }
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
