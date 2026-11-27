#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <generator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "Intent.hh"
#include "Ir.hh"
#include "IrValidation.hh"
#include "Operation.hh"
#include "Outcome.hh"
#include "SetRegistration.hh"

namespace svg_editor::interpreter {

struct ParsedCommandView {
    std::span<const std::string> words;

    [[nodiscard]] std::string_view name() const {
        return words.empty() ? std::string_view{}
                             : std::string_view{words.front()};
    }

    [[nodiscard]] std::span<const std::string> arguments() const {
        return words.empty() ? std::span<const std::string>{}
                             : words.subspan(1);
    }
};

struct CommandOutput {
    std::string text;
};

using CommandResult = std::variant<ir::Result, CommandOutput>;

class ReadIntentFlow {
public:
    virtual ~ReadIntentFlow() = default;
    virtual Outcome execute(const ReadIntent& intent) = 0;
};

class IntentFlow : public ReadIntentFlow {
public:
    using ReadIntentFlow::execute;
    virtual Outcome execute(const TreeIntent& intent) = 0;
    [[nodiscard]] virtual std::optional<ir::Result> last_result() const = 0;
};

using UserReadFn = CommandResult (*)(ParsedCommandView command,
                                     ir::ReadFlow& flow);
using UserWriteFn = CommandResult (*)(ParsedCommandView command,
                                      ir::Flow& flow);
using UserOneShotFn =
    std::expected<ir::Operation, ir::Failure> (*)(ParsedCommandView command);
using UserCommandHandler =
    std::variant<UserReadFn, UserWriteFn, UserOneShotFn>;

struct ProjectedEntity {
    ir::Entity entity;
    std::vector<ir::EntityId> hidden;
};

struct TargetContext {
    ir::TypeId type;
    std::optional<ir::Entity> entity;
    std::optional<ir::Entity> parent;
};

using ProjectFunction = std::expected<ProjectedEntity, ir::Failure> (*)(
    ir::EntityRef node, ReadIntentFlow& flow);

using TypeOperationHandler = ir::Result (*)(
    ir::OperationKind kind, const ir::Operation& operation,
    const TargetContext& target, IntentFlow& intents);

using BriefGenerator = std::generator<std::string> (*)(
    const ir::Entity& entity, ReadIntentFlow& intents);

struct TypeOperationRegistration {
    ir::OperationKind kind;
    TypeOperationHandler handle = nullptr;
};

struct ProjectionSelector {
    DataKind data_kind;

    friend bool operator==(const ProjectionSelector&,
                           const ProjectionSelector&) = default;
};

struct ProjectionSelectorHash {
    [[nodiscard]] std::size_t operator()(const ProjectionSelector& value) const noexcept {
        return DataKindHash{}(value.data_kind);
    }
};

struct DataRegistration {
    std::string plugin_id;
    ir::TypeDescriptor descriptor;
    std::optional<DataKind> data_kind;
    ProjectFunction project = nullptr;
};

struct OperationRegistration {
    std::string plugin_id;
    std::string type_id;
    std::vector<TypeOperationRegistration> handlers;
};

// Several plugins may decorate the same frontend type. An empty type_id is a global
// decorator. Their generators run in registration order and the interpreter owns
// whitespace and final joining.
struct BriefRegistration {
    std::string plugin_id;
    ir::TypeId type_id;
    BriefGenerator generate = nullptr;
};

inline bool type_specific_operation(ir::OperationKind kind) {
    static const std::unordered_set<ir::OperationKind> kinds{
        ir::OperationKind::Move,     ir::OperationKind::Scale,
        ir::OperationKind::Delete,   ir::OperationKind::Group,
        ir::OperationKind::Ungroup,  ir::OperationKind::AddTo,
        ir::OperationKind::Front,    ir::OperationKind::Back,
        ir::OperationKind::SetProperty,
    };
    return kinds.contains(kind);
}

class DataPluginSet {
public:
    [[nodiscard]] bool add(DataRegistration registration);

    [[nodiscard]] std::span<const DataRegistration> registrations() const {
        return registrations_;
    }
    [[nodiscard]] const std::vector<std::string>& warnings() const {
        return warnings_;
    }

private:
    std::vector<DataRegistration> registrations_;
    std::unordered_set<ProjectionSelector, ProjectionSelectorHash> selectors_;
    std::vector<std::string> warnings_;
};

class OperationPluginSet {
public:
    [[nodiscard]] bool add(OperationRegistration registration);

    [[nodiscard]] std::span<const OperationRegistration> registrations() const {
        return registrations_;
    }
    [[nodiscard]] const std::vector<std::string>& warnings() const {
        return warnings_;
    }

private:
    std::vector<OperationRegistration> registrations_;
    std::vector<std::string> warnings_;
};

class BriefPluginSet {
public:
    [[nodiscard]] bool add(BriefRegistration registration);

    [[nodiscard]] std::span<const BriefRegistration> registrations() const {
        return registrations_;
    }
    [[nodiscard]] const std::vector<std::string>& warnings() const {
        return warnings_;
    }

private:
    std::vector<BriefRegistration> registrations_;
    std::vector<std::string> warnings_;
};

inline bool DataPluginSet::add(DataRegistration registration) {
    if (registration.plugin_id.empty()) {
        warnings_.push_back("data registration has no plugin id");
        return false;
    }
    const bool projected = registration.project != nullptr;
    if (registration.data_kind.has_value() != projected) {
        warnings_.push_back(
            projected ? "data projector has no data-kind selector"
                      : "data-kind selector has no projector");
        return false;
    }
    if (projected && registration.descriptor.base_type != "svg:g") {
        warnings_.push_back("invalid projection selector for " +
                            registration.descriptor.id);
        return false;
    }
    if (const std::optional<std::string> problem =
            ir::validate_schema(registration.descriptor)) {
        warnings_.push_back(*problem);
        return false;
    }
    for (const DataRegistration& existing : registrations_) {
        if (existing.descriptor.id == registration.descriptor.id) {
            warnings_.push_back("duplicate frontend type '" +
                                registration.descriptor.id + "'");
            return false;
        }
    }
    if (projected) {
        const ProjectionSelector selector{*registration.data_kind};
        if (!selectors_.insert(selector).second) {
            warnings_.push_back("duplicate projection selector '" +
                                selector.data_kind.value() + "'");
            return false;
        }
    }
    registrations_.push_back(std::move(registration));
    return true;
}

inline bool OperationPluginSet::add(OperationRegistration registration) {
    if (registration.plugin_id.empty() ||
        !ir::valid_type_id(registration.type_id)) {
        warnings_.push_back(
            "operation registration has an invalid plugin or type id");
        return false;
    }
    if (registration.handlers.empty()) {
        warnings_.push_back("operation registration has no handlers for " +
                            registration.type_id);
        return false;
    }

    std::unordered_set<ir::OperationKind> seen;
    for (const TypeOperationRegistration& handler : registration.handlers) {
        if (!type_specific_operation(handler.kind) ||
            handler.handle == nullptr) {
            warnings_.push_back(
                "invalid type operation handler for " +
                registration.type_id);
            return false;
        }
        if (!seen.insert(handler.kind).second) {
            warnings_.push_back("duplicate type operation handler for " +
                                registration.type_id);
            return false;
        }
        for (const OperationRegistration& existing : registrations_) {
            if (existing.type_id != registration.type_id) continue;
            for (const TypeOperationRegistration& prior : existing.handlers) {
                if (prior.kind == handler.kind) {
                    warnings_.push_back(
                        "duplicate type operation handler for " +
                        registration.type_id);
                    return false;
                }
            }
        }
    }
    registrations_.push_back(std::move(registration));
    return true;
}

inline bool BriefPluginSet::add(BriefRegistration registration) {
    if (registration.plugin_id.empty() ||
        (!registration.type_id.empty() &&
         !ir::valid_type_id(registration.type_id))) {
        warnings_.push_back(
            "brief registration has an invalid plugin or type id");
        return false;
    }
    if (registration.generate == nullptr) {
        warnings_.push_back(
            "brief registration for '" + registration.type_id +
            "' has no generator");
        return false;
    }
    registrations_.push_back(std::move(registration));
    return true;
}

}  // namespace svg_editor::interpreter
