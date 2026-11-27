#pragma once

#include <cstddef>
#include <expected>
#include <functional>
#include <generator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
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
    void merge(BriefPluginSet& staged, const std::string& source);

    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] bool has_type(std::string_view type_id) const;
    [[nodiscard]] ir::TreeView tree();
    [[nodiscard]] std::optional<ir::Entity> entity(std::string_view id);
    [[nodiscard]] std::optional<ir::Entity> parent(std::string_view id);

    Result dispatch(const ir::Operation& operation);
    Result query(const ir::Operation& operation);
    CommandResult invoke_command(UserCommandHandler handler,
                                 ParsedCommandView command);
    [[nodiscard]] bool has_operation_handler(ir::TypeId type,
                                             ir::OperationKind kind) const;

private:
    class ReadSession final : public ir::ReadFlow {
    public:
        explicit ReadSession(Interpreter& interpreter) : interpreter_(interpreter) {}
        Result execute(const ir::Operation& operation) override;

    private:
        Interpreter& interpreter_;
    };

    class FlowSession final : public ir::Flow {
    public:
        FlowSession(Interpreter& interpreter, bool writable, bool allow_hidden = false)
            : interpreter_(interpreter), writable_(writable), allow_hidden_(allow_hidden) {}
        Result execute(const ir::Operation& operation) override;
        [[nodiscard]] bool writable() const override { return writable_; }
        [[nodiscard]] bool allow_hidden() const { return allow_hidden_; }

        std::size_t steps = 0;
        std::size_t writes = 0;
        std::optional<event::EditEvent> only_event;
        std::size_t depth = 0;

    private:
        Interpreter& interpreter_;
        bool writable_;
        bool allow_hidden_;
    };

    class ProjectorFlow final : public ReadIntentFlow {
    public:
        explicit ProjectorFlow(Interpreter& interpreter)
            : interpreter_(interpreter) {}

        Outcome execute(const ReadIntent& intent) override;

    private:
        Interpreter& interpreter_;
    };

    class IntentSession final : public IntentFlow {
    public:
        IntentSession(Interpreter& interpreter, FlowSession& flow)
            : interpreter_(interpreter), flow_(flow) {}

        Outcome execute(const ReadIntent& intent) override;
        Outcome execute(const TreeIntent& intent) override;
        [[nodiscard]] std::optional<Result> last_result() const override {
            return last_result_;
        }
        [[nodiscard]] bool has_failure() const { return has_failure_; }
        [[nodiscard]] const Result& failure() const { return failure_; }

    private:
        Interpreter& interpreter_;
        FlowSession& flow_;
        bool has_failure_ = false;
        Result failure_;
        std::optional<Result> last_result_;
    };

    struct IndexedEntity {
        Id node = no_id;
        ir::Entity entity;
        bool hidden = false;
    };

    struct TypeHandlers {
        std::string plugin_id;
        std::unordered_map<ir::OperationKind, TypeOperationHandler> operations;
    };

    struct TypeHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
            return std::hash<std::string_view>{}(value);
        }
    };

    template<typename T>
    using TypeMap =
        std::unordered_map<ir::TypeId, T, TypeHash, std::equal_to<>>;

    struct ProjectionIndex {
        std::vector<IndexedEntity> nodes;
        std::vector<Id> hidden;
        std::unordered_map<Id, std::size_t> by_node;
        TypeMap<std::size_t> by_id;
    };

    Result dispatch_in_transaction(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_typed(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_core(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_primitive(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_intent(const Intent& intent, FlowSession& flow, bool counts_as_write,
                           bool allow_hidden);
    Result dispatch_primitive_property(const ir::PropertyRef& property, FlowSession& flow);
    Result dispatch_write_property(const ir::WriteProperty& property, FlowSession& flow);
    Result dispatch_read_property(const ir::PropertyRef& property);
    Result execute_read(const ir::Operation& operation);
    std::optional<ir::Entity> target_entity(const ir::EntityRef& reference,
                                            bool include_hidden = false);
    Result from_backend(const Outcome& outcome);
    std::optional<Intent> translate_operation(const ir::Operation& operation);
    std::optional<NodeRef> backend_ref(const ir::EntityRef& reference) const;
    std::optional<Id> resolve_raw_entity(const ir::EntityRef& reference) const;
    std::optional<Id> resolve_entity(const ir::EntityRef& reference,
                                     bool include_hidden = false);
    std::optional<Id> direct_node(std::string_view id) const;
    std::optional<NodeView> backend_node(Id node);
    std::vector<Id> backend_children(Id node);
    ProjectionIndex build_index();
    ir::Entity project_node(Id node);
    ir::Entity standard_projection(Id node);
    std::optional<ir::Value> standard_property(Id node, std::string_view name);
    std::optional<ir::Entity> entity_for(Id node);
    std::optional<ir::Entity> parent_entity(const ProjectionIndex& index, Id node);
    std::generator<std::string> brief_fragments(const ir::Entity& entity);
    std::string project_brief(Id node, bool raw = false);
    ir::NodeView project_show(Id node);
    ir::NodeView project_raw_show(Id node);
    ir::ChildrenView project_children(Id node);
    ir::ChildrenView project_raw_children(Id node);
    std::optional<Id> visible_node(const ProjectionIndex& index,
                                   const ir::EntityRef& reference);

    ir::Report translate_event(const Event& event) const;
    ir::HistoryView translate_history(const HistoryView& history) const;
    ir::Failure translate_refusal(const Refusal& refusal, ResultKind kind) const;

    Document& document_;
    Planner& planner_;
    std::vector<DataRegistration> data_;
    TypeMap<std::size_t> data_by_type_;
    TypeMap<TypeHandlers> handlers_by_type_;
    std::vector<BriefRegistration> briefs_;
    std::vector<std::string> warnings_;
};

}  // namespace svg_editor::interpreter
