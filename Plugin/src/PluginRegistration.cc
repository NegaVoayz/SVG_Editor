#include "PluginRuntime.hh"

#include <algorithm>
#include <cctype>
#include <exception>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace svg_editor::plugin {

namespace {

bool valid_plugin_id(std::string_view id) {
    if (id.empty() || id.find('.') == std::string_view::npos) return false;
    return std::all_of(id.begin(), id.end(), [](char character) {
        return std::isalnum(static_cast<unsigned char>(character)) != 0 ||
               character == '.' || character == '-' || character == '_';
    });
}

}  // namespace

bool PluginRuntime::load_registrations(
    RegisterFunction register_commands, RegisterDataFunction register_data,
    RegisterOperationsFunction register_operations,
    RegisterBriefsFunction register_briefs,
    const std::filesystem::path& path) {
    CommandSet staged_commands;
    interpreter::DataPluginSet staged_data;
    interpreter::OperationPluginSet staged_operations;
    interpreter::BriefPluginSet staged_briefs;
    try {
        if (register_commands != nullptr) register_commands(staged_commands);
        if (register_data != nullptr) register_data(staged_data);
        if (register_operations != nullptr) {
            register_operations(staged_operations);
        }
        if (register_briefs != nullptr) register_briefs(staged_briefs);
    } catch (const std::exception& failure) {
        warnings_.push_back(path.filename().string() +
                            ": registration failed: " + failure.what());
        return false;
    } catch (...) {
        warnings_.push_back(path.filename().string() +
                            ": registration failed: unknown exception");
        return false;
    }

    bool invalid = false;
    const auto reject = [&](std::string message) {
        warnings_.push_back(path.filename().string() + ": " +
                            std::move(message));
        invalid = true;
    };
    for (const std::string& warning : staged_commands.warnings()) {
        reject(warning);
    }
    for (const CommandRegistration& command : staged_commands.commands()) {
        if (reserved(command.name) ||
            commands_.find(command.name) != nullptr) {
            reject("cannot replace command '" + command.name + "'");
        }
    }

    std::unordered_set<std::string> staged_types;
    std::unordered_set<interpreter::ProjectionSelector,
                       interpreter::ProjectionSelectorHash>
        staged_selectors;
    for (const std::string& warning : staged_data.warnings()) {
        reject(warning);
    }
    for (const interpreter::DataRegistration& registration :
         staged_data.registrations()) {
        if (!valid_plugin_id(registration.plugin_id)) {
            reject("invalid data plugin id '" + registration.plugin_id + "'");
        }
        if (interpreter_.has_type(registration.descriptor.id)) {
            reject("duplicate frontend type '" + registration.descriptor.id +
                   "'");
        }
        if (registration.project != nullptr) {
            const interpreter::ProjectionSelector selector{
                *registration.data_kind};
            if (interpreter_.has_projection_selector(selector) ||
                !staged_selectors.insert(selector).second) {
                reject("duplicate projection selector '" +
                       selector.data_kind.value() + "'");
            }
        }
        staged_types.insert(registration.descriptor.id);
    }

    for (const std::string& warning : staged_operations.warnings()) {
        reject(warning);
    }
    for (const interpreter::OperationRegistration& registration :
         staged_operations.registrations()) {
        if (!valid_plugin_id(registration.plugin_id)) {
            reject("invalid operation plugin id '" + registration.plugin_id +
                   "'");
        }
        if (!staged_types.contains(registration.type_id) &&
            !interpreter_.has_type(registration.type_id)) {
            reject("operation plugin names an unregistered type '" +
                   registration.type_id + "'");
        }
        for (const interpreter::TypeOperationRegistration& handler :
             registration.handlers) {
            if (interpreter_.has_operation_handler(registration.type_id,
                                                   handler.kind)) {
                reject("duplicate operation handler for '" +
                       registration.type_id + "'");
            }
        }
    }

    for (const std::string& warning : staged_briefs.warnings()) {
        reject(warning);
    }
    for (const interpreter::BriefRegistration& registration :
         staged_briefs.registrations()) {
        if (!valid_plugin_id(registration.plugin_id)) {
            reject("invalid brief plugin id '" + registration.plugin_id + "'");
        }
        if (!registration.type_id.empty() &&
            !staged_types.contains(registration.type_id) &&
            !interpreter_.has_type(registration.type_id)) {
            reject("brief plugin names an unregistered type '" +
                   registration.type_id + "'");
        }
    }
    if (invalid) return false;

    CommandSet candidate_commands;
    interpreter::Interpreter::RegistrationState candidate_registration;
    try {
        candidate_commands = commands_;
        for (const CommandRegistration& command : staged_commands.commands()) {
            if (!candidate_commands.add(command.name, command.help,
                                        command.execute)) {
                reject("could not register command '" + command.name + "'");
            }
        }
        candidate_registration = interpreter_.registration_state();
        interpreter_.merge_registration(candidate_registration, staged_data,
                                        path.filename().string());
        interpreter_.merge_registration(candidate_registration,
                                        staged_operations,
                                        path.filename().string());
        interpreter_.merge_registration(candidate_registration, staged_briefs,
                                        path.filename().string());
    } catch (const std::exception& failure) {
        reject(std::string{"registration preparation failed: "} +
               failure.what());
    } catch (...) {
        reject("registration preparation failed");
    }
    if (invalid) return false;

    static_assert(
        std::is_nothrow_move_assignable_v<CommandSet>,
        "publishing a prepared command set must not strand DLL callbacks");
    const std::size_t previous_warnings = interpreter_.warnings().size();
    commands_ = std::move(candidate_commands);
    interpreter_.publish_registration(std::move(candidate_registration));
    for (std::size_t index = previous_warnings;
         index < interpreter_.warnings().size(); ++index) {
        const std::string& warning = interpreter_.warnings()[index];
        if (warning.starts_with(path.filename().string() + ":")) {
            warnings_.push_back(warning);
        }
    }
    return true;
}

}  // namespace svg_editor::plugin
