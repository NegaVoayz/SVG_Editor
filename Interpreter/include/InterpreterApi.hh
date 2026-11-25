#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Intent.hh"
#include "Ir.hh"
#include "Operation.hh"
#include "Outcome.hh"

namespace svg_editor::interpreter {

// The privileged interface used while an interpreter callback runs. It is valid only for
// the duration of the callback. Command plugins get the narrower frontend session from
// Plugin.hh instead.
class BackendSession {
public:
    virtual ~BackendSession() = default;

    [[nodiscard]] virtual bool has_document() const = 0;
    [[nodiscard]] virtual Id root() const = 0;
    [[nodiscard]] virtual std::optional<Node> node(Id id) const = 0;
    [[nodiscard]] virtual bool has_node(Id id) const = 0;
    [[nodiscard]] virtual std::vector<Id> children(Id parent) const = 0;
    [[nodiscard]] virtual std::optional<Id> parent(Id node) const = 0;
    [[nodiscard]] virtual std::optional<Id> find(std::string_view svg_id) const = 0;
    [[nodiscard]] virtual Transform transform(Id node) const = 0;
    [[nodiscard]] virtual std::size_t element_count() const = 0;

    virtual Outcome dispatch_backend(const Intent& intent) = 0;
    virtual Outcome apply_backend(std::span<const TreeChangeIntent> intents,
                                  std::string summary) = 0;
};

struct ProjectedEntity {
    ir::Entity entity;
    std::vector<Id> hidden;
};

using ProjectFunction =
    std::optional<ProjectedEntity> (*)(Id node, BackendSession& session);
using InterceptFunction =
    std::optional<Outcome> (*)(const Intent& intent, BackendSession& session);
using CreateBoxFunction =
    Outcome (*)(const operation::CreateBox& intent, BackendSession& session);

struct DataRegistration {
    std::string plugin_id;
    ir::TypeDescriptor descriptor;
    ProjectFunction project = nullptr;
};

struct OperationRegistration {
    std::string plugin_id;
    std::string type_id;
    InterceptFunction intercept = nullptr;
};

class DataPluginSet {
public:
    [[nodiscard]] bool add(DataRegistration registration);
    [[nodiscard]] std::span<const DataRegistration> registrations() const {
        return registrations_;
    }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }

private:
    std::vector<DataRegistration> registrations_;
    std::vector<std::string> warnings_;
};

class OperationPluginSet {
public:
    [[nodiscard]] bool add(OperationRegistration registration);
    void set_create_box(CreateBoxFunction function) { create_box_ = function; }

    [[nodiscard]] std::span<const OperationRegistration> registrations() const {
        return registrations_;
    }
    [[nodiscard]] CreateBoxFunction create_box() const { return create_box_; }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }

private:
    std::vector<OperationRegistration> registrations_;
    CreateBoxFunction create_box_ = nullptr;
    std::vector<std::string> warnings_;
};

inline bool DataPluginSet::add(DataRegistration registration) {
    if (registration.plugin_id.empty()) {
        warnings_.push_back("data registration has no plugin id");
        return false;
    }
    if (!ir::valid_type_id(registration.descriptor.id)) {
        warnings_.push_back("invalid frontend type id: " + registration.descriptor.id);
        return false;
    }
    if (registration.descriptor.display_name.empty() || registration.project == nullptr) {
        warnings_.push_back("incomplete data registration for " + registration.descriptor.id);
        return false;
    }
    registrations_.push_back(std::move(registration));
    return true;
}

inline bool OperationPluginSet::add(OperationRegistration registration) {
    if (registration.plugin_id.empty() || !ir::valid_type_id(registration.type_id) ||
        registration.intercept == nullptr) {
        warnings_.push_back("incomplete operation registration");
        return false;
    }
    registrations_.push_back(std::move(registration));
    return true;
}

}  // namespace svg_editor::interpreter
