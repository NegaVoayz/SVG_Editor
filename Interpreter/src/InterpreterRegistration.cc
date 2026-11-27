#include "Interpreter.hh"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Read.hh"

namespace svg_editor::interpreter {

Interpreter::Interpreter(Planner& planner) : planner_(planner) {}

Interpreter::RegistrationState Interpreter::registration_state() const {
    return RegistrationState{data_, data_by_type_, projection_by_selector_,
                             handlers_by_type_, briefs_, warnings_};
}

void Interpreter::publish_registration(RegistrationState state) noexcept {
    data_ = std::move(state.data);
    data_by_type_ = std::move(state.data_by_type);
    projection_by_selector_ = std::move(state.projection_by_selector);
    handlers_by_type_ = std::move(state.handlers_by_type);
    briefs_ = std::move(state.briefs);
    warnings_ = std::move(state.warnings);
    invalidate_projection();
}

void Interpreter::merge_registration(RegistrationState& state,
                                     DataPluginSet& staged,
                                     const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        state.warnings.push_back(source + ": " + warning);
    }
    for (const DataRegistration& registration : staged.registrations()) {
        if (state.data_by_type.contains(registration.descriptor.id)) {
            state.warnings.push_back(
                source + ": duplicate frontend type '" +
                registration.descriptor.id + "'; keeping the first");
            continue;
        }
        state.data_by_type.emplace(registration.descriptor.id,
                                   state.data.size());
        if (registration.project != nullptr) {
            state.projection_by_selector.emplace(
                ProjectionSelector{*registration.data_kind},
                state.data.size());
        }
        state.data.push_back(registration);
    }
}

void Interpreter::merge_registration(RegistrationState& state,
                                     OperationPluginSet& staged,
                                     const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        state.warnings.push_back(source + ": " + warning);
    }
    for (const OperationRegistration& registration : staged.registrations()) {
        if (!state.data_by_type.contains(registration.type_id)) {
            state.warnings.push_back(
                source + ": operation plugin names an unregistered type '" +
                registration.type_id + "'");
            continue;
        }
        auto [located, inserted] = state.handlers_by_type.try_emplace(
            registration.type_id, TypeHandlers{registration.plugin_id, {}});
        TypeHandlers& handlers = located->second;
        if (inserted) handlers.plugin_id = registration.plugin_id;
        for (const TypeOperationRegistration& operation : registration.handlers) {
            if (!handlers.operations.emplace(operation.kind,
                                             operation.handle).second) {
                state.warnings.push_back(
                    source + ": duplicate operation handler for '" +
                    registration.type_id + "'; keeping the first");
            }
        }
    }
}

void Interpreter::merge_registration(RegistrationState& state,
                                     BriefPluginSet& staged,
                                     const std::string& source) {
    for (const std::string& warning : staged.warnings()) {
        state.warnings.push_back(source + ": " + warning);
    }
    for (const BriefRegistration& registration : staged.registrations()) {
        if (!registration.type_id.empty() &&
            !state.data_by_type.contains(registration.type_id)) {
            state.warnings.push_back(
                source + ": brief plugin names an unregistered type '" +
                registration.type_id + "'");
            continue;
        }
        state.briefs.push_back(registration);
    }
}

void Interpreter::merge(DataPluginSet& staged, const std::string& source) {
    RegistrationState state = registration_state();
    merge_registration(state, staged, source);
    publish_registration(std::move(state));
}

void Interpreter::merge(OperationPluginSet& staged, const std::string& source) {
    RegistrationState state = registration_state();
    merge_registration(state, staged, source);
    publish_registration(std::move(state));
}

void Interpreter::merge(BriefPluginSet& staged, const std::string& source) {
    RegistrationState state = registration_state();
    merge_registration(state, staged, source);
    publish_registration(std::move(state));
}

bool Interpreter::has_type(std::string_view type_id) const {
    return data_by_type_.contains(type_id);
}

bool Interpreter::has_projection_selector(
    const ProjectionSelector& selector) const {
    return projection_by_selector_.contains(selector);
}

ir::TreeView Interpreter::tree() {
    ReadSession session{*this};
    ir::ReadFlow flow{&session, &ReadSession::callback};
    const ir::Result result = ir::read_tree(flow);
    if (!result.ok()) return {};
    const auto* view = std::get_if<ir::View>(&result.result);
    if (view == nullptr) return {};
    const auto* tree = std::get_if<ir::TreeView>(view);
    return tree == nullptr ? ir::TreeView{} : *tree;
}

std::optional<ir::Entity> Interpreter::entity(std::string_view id) {
    const auto index = projection_index();
    if (!index) return std::nullopt;
    const auto entry = (*index)->by_id.find(id);
    if (entry == (*index)->by_id.end() ||
        (*index)->nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return (*index)->nodes[entry->second].entity;
}

std::optional<ir::Entity> Interpreter::parent(std::string_view id) {
    const auto index = projection_index();
    if (!index) return std::nullopt;
    const auto entry = (*index)->by_id.find(id);
    if (entry == (*index)->by_id.end() ||
        (*index)->nodes[entry->second].hidden) {
        return std::nullopt;
    }
    return parent_entity(**index, (*index)->nodes[entry->second].node);
}

std::optional<NodeRef> Interpreter::backend_ref(
    const ir::EntityRef& reference) const {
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

std::expected<std::optional<Id>, ir::Failure> Interpreter::resolve_entity(
    const ir::EntityRef& reference, bool include_hidden) {
    if (reference.is_root() || reference.id == "svg") {
        const Id root = planner_.root();
        return root == no_id ? std::nullopt : std::optional<Id>{root};
    }
    if (include_hidden) return direct_node(reference.id);
    const auto index = projection_index();
    if (!index) return std::unexpected(index.error());
    return visible_node(**index, reference);
}

}  // namespace svg_editor::interpreter
