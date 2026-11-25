#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "InterpreterApi.hh"
#include "Ir.hh"
#include "Operation.hh"
#include "Planner.hh"

class Document;

namespace svg_editor::interpreter {

using Result = ir::Result;
using ResultKind = ir::ResultKind;

class Interpreter {
public:
    Interpreter(Document& document, Planner& planner);

    Interpreter(const Interpreter&) = delete;
    Interpreter& operator=(const Interpreter&) = delete;

    void merge(DataPluginSet& staged, const std::string& source);
    void merge(OperationPluginSet& staged, const std::string& source);

    // Returns no value when no registered exact phrase matches. A matching phrase always
    // returns either the parsed frontend operation or a typed parse failure.
    [[nodiscard]] std::optional<std::expected<operation::Operation, ir::Failure>>
    parse_operation(std::span<const std::string> words);

    [[nodiscard]] bool has_operation_phrase(std::string_view phrase) const;
    [[nodiscard]] std::string help() const;
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] bool has_type(std::string_view type_id) const;
    [[nodiscard]] ir::TreeView tree() { return project_tree(); }
    [[nodiscard]] std::optional<ir::Entity> entity(std::string_view id);
    [[nodiscard]] std::optional<ir::Entity> parent(std::string_view id);

    Result dispatch(const operation::Operation& operation);

private:
    class Session final : public BackendSession {
    public:
        Session(Interpreter& interpreter) : interpreter_(interpreter) {}

        bool has_document() const override;
        Id root() const override;
        std::optional<Node> node(Id id) const override;
        bool has_node(Id id) const override;
        std::vector<Id> children(Id parent) const override;
        std::optional<Id> parent(Id node) const override;
        std::optional<Id> find(std::string_view svg_id) const override;
        Transform transform(Id node) const override;
        std::size_t element_count() const override;
        Outcome dispatch_backend(const Intent& intent) override;
        Outcome apply_backend(std::span<const TreeChangeIntent> intents,
                              std::string summary) override;

    private:
        Interpreter& interpreter_;
    };

    struct IndexedEntity {
        Id node = no_id;
        ir::Entity entity;
        bool hidden = false;
    };

    struct ProjectionIndex {
        std::vector<IndexedEntity> nodes;
        std::vector<Id> hidden;
    };

    struct ExtensionBinding {
        std::string phrase;
        std::vector<std::string> words;
        std::size_t registration_index = 0;
    };

    Result dispatch_intent(const Intent& intent);
    Result dispatch_property(const operation::SetProperty& property);
    Result dispatch_plugin_result(const PluginResult& result);
    Result from_backend(const Outcome& outcome);
    std::optional<Intent> translate_operation(const operation::Operation& operation);
    std::expected<Intent, ir::Failure> translate_core_property(
        const operation::SetProperty& property, const NodeRef& node) const;
    std::optional<NodeRef> backend_ref(const operation::EntityRef& reference);

    ProjectionIndex build_index();
    ir::Entity project_node(Id node);
    ir::Entity standard_projection(Id node);
    std::optional<ir::Entity> entity_for(Id node);
    std::optional<ir::Entity> parent_entity(const ProjectionIndex& index, Id node);
    ir::TreeView project_tree(std::optional<Id> root = std::nullopt);
    ir::NodeView project_show(Id node);
    std::optional<Id> visible_node(const ProjectionIndex& index,
                                   const operation::EntityRef& reference);

    ir::Report translate_event(const Event& event) const;
    ir::HistoryView translate_history(const HistoryView& history) const;
    ir::Failure translate_refusal(const Refusal& refusal, ResultKind kind) const;

    Document& document_;
    Planner& planner_;
    std::vector<DataRegistration> data_;
    std::vector<OperationRegistration> operations_;
    std::vector<ExtensionBinding> extensions_;
    std::vector<std::string> warnings_;
};

}  // namespace svg_editor::interpreter
