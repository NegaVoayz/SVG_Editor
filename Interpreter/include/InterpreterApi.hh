#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Intent.hh"
#include "Ir.hh"
#include "Operation.hh"
#include "Outcome.hh"

namespace svg_editor::interpreter {

// The privileged backend view used only while an interpreter callback runs. Frontend
// command plugins never receive this type; they receive the IR-only session in Plugin.hh.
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

enum class Disposition {
    Pass,
    Translate,
    Refuse,
    Report,
};

// An operation plugin answers with frontend-facing data. Translate is one atomic backend
// batch; Refuse and Report never touch the backend.
struct PluginResult {
    Disposition disposition = Disposition::Pass;
    std::vector<TreeChangeIntent> edits;
    std::string summary;
    ir::Report report;
    ir::Failure failure;

    static PluginResult pass() { return {}; }

    static PluginResult translated(std::vector<TreeChangeIntent> edits, std::string summary) {
        PluginResult result;
        result.disposition = Disposition::Translate;
        result.edits = std::move(edits);
        result.summary = std::move(summary);
        return result;
    }

    static PluginResult refused(ir::Failure failure) {
        PluginResult result;
        result.disposition = Disposition::Refuse;
        result.failure = std::move(failure);
        return result;
    }

    static PluginResult reported(ir::Report report) {
        PluginResult result;
        result.disposition = Disposition::Report;
        result.report = std::move(report);
        return result;
    }
};

// The target anchor is already resolved by the interpreter. A plugin therefore works in
// terms of its durable backend anchor and never receives a storage handle selected by the
// frontend.
using InterceptFunction = PluginResult (*)(const Intent& intent, BackendSession& session,
                                           Id anchor);

// Every frontend property assignment reaches this hook before core attribute parsing. The
// interpreter has already resolved the frontend entity to a durable backend anchor. The
// plugin decides whether the tag belongs to its virtual type and returns backend edits, a
// refusal, a report, or Pass to let the core property translator handle it.
using PropertyFunction =
    PluginResult (*)(const operation::SetProperty& property, BackendSession& session, Id anchor);

struct ParsedOperationView {
    std::string_view phrase;
    std::span<const std::string> arguments;
};

using ParseOperationFunction =
    std::expected<operation::ExtensionOperation, ir::Failure> (*)(ParsedOperationView operation);

using TranslateOperationFunction =
    PluginResult (*)(const operation::ExtensionOperation& operation, BackendSession& session);

struct ExtensionDeclaration {
    std::string phrase;
    std::string help;
    ParseOperationFunction parse = nullptr;
    TranslateOperationFunction translate = nullptr;
};

struct DataRegistration {
    std::string plugin_id;
    ir::TypeDescriptor descriptor;
    ProjectFunction project = nullptr;
};

struct OperationRegistration {
    std::string plugin_id;
    std::string type_id;
    std::optional<ExtensionDeclaration> extension;
    InterceptFunction intercept = nullptr;
    PropertyFunction set_property = nullptr;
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

    [[nodiscard]] std::span<const OperationRegistration> registrations() const {
        return registrations_;
    }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }

private:
    std::vector<OperationRegistration> registrations_;
    std::vector<std::string> warnings_;
};

inline bool DataPluginSet::add(DataRegistration registration) {
    if (registration.plugin_id.empty()) {
        warnings_.push_back("data registration has no plugin id");
        return false;
    }
    if (registration.project == nullptr) {
        warnings_.push_back("incomplete data registration for " + registration.descriptor.id);
        return false;
    }
    if (const std::optional<std::string> problem =
            ir::validate_schema(registration.descriptor)) {
        warnings_.push_back(*problem);
        return false;
    }
    registrations_.push_back(std::move(registration));
    return true;
}

inline bool OperationPluginSet::add(OperationRegistration registration) {
    if (registration.plugin_id.empty() || !ir::valid_type_id(registration.type_id)) {
        warnings_.push_back("operation registration has an invalid plugin or type id");
        return false;
    }
    if (!registration.extension && registration.intercept == nullptr &&
        registration.set_property == nullptr) {
        warnings_.push_back("operation registration has no parser, interceptor, or property hook");
        return false;
    }
    if (registration.extension) {
        const ExtensionDeclaration& extension = *registration.extension;
        if (extension.phrase.empty() || extension.phrase.find_first_of(" \t\r\n") == 0 ||
            extension.phrase.find("  ") != std::string::npos || extension.parse == nullptr ||
            extension.translate == nullptr || extension.help.empty()) {
            warnings_.push_back("invalid extension operation for " + registration.type_id);
            return false;
        }
        for (const OperationRegistration& existing : registrations_) {
            if (existing.extension && existing.extension->phrase == extension.phrase) {
                warnings_.push_back("duplicate extension operation: " + extension.phrase);
                return false;
            }
        }
    }
    if (registration.intercept != nullptr) {
        for (const OperationRegistration& existing : registrations_) {
            if (existing.type_id == registration.type_id && existing.intercept != nullptr) {
                warnings_.push_back("duplicate operation interceptor for " +
                                    registration.type_id);
                return false;
            }
        }
    }
    if (registration.set_property != nullptr) {
        for (const OperationRegistration& existing : registrations_) {
            if (existing.type_id == registration.type_id &&
                existing.set_property != nullptr) {
                warnings_.push_back("duplicate plugin property hook for " + registration.type_id);
                return false;
            }
        }
    }
    registrations_.push_back(std::move(registration));
    return true;
}

}  // namespace svg_editor::interpreter
