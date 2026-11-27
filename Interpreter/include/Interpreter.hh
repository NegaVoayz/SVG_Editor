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

namespace svg_editor::plugin {
class PluginRuntime;
}

namespace svg_editor::interpreter {

using Result = ir::Result;
using ResultKind = ir::ResultKind;

class Interpreter {
public:
    explicit Interpreter(Planner& planner);

    Interpreter(const Interpreter&) = delete;
    Interpreter& operator=(const Interpreter&) = delete;

    void merge(DataPluginSet& staged, const std::string& source);
    void merge(OperationPluginSet& staged, const std::string& source);
    void merge(BriefPluginSet& staged, const std::string& source);

    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] bool has_type(std::string_view type_id) const;
    [[nodiscard]] bool has_projection_selector(
        const ProjectionSelector& selector) const;
    [[nodiscard]] ir::TreeView tree();
    [[nodiscard]] std::optional<ir::Entity> entity(std::string_view id);
    [[nodiscard]] std::optional<ir::Entity> parent(std::string_view id);

    Result dispatch(const ir::Operation& operation);
    Result query(const ir::Operation& operation);
    CommandResult invoke_command(UserCommandHandler handler,
                                 ParsedCommandView command);
    CommandResult invoke_read_command(UserReadFn callback,
                                      ParsedCommandView command);
    CommandResult invoke_one_shot_command(UserOneShotFn callback,
                                          ParsedCommandView command);
    CommandResult invoke_write_command(UserWriteFn callback,
                                       ParsedCommandView command);
    CommandResult execute_one_shot(UserOneShotFn callback,
                                   ParsedCommandView command);
    CommandResult execute_write_command(UserWriteFn callback,
                                        ParsedCommandView command);
    CommandResult command_exception(std::string message) const;
    std::string command_summary(const CommandResult& result) const;
    [[nodiscard]] bool has_operation_handler(ir::TypeId type,
                                             ir::OperationKind kind) const;

private:
    friend class svg_editor::plugin::PluginRuntime;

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
        [[nodiscard]] bool failed() const { return failure_.has_value(); }
        [[nodiscard]] const Result& failure() const { return *failure_; }

        std::size_t steps = 0;
        std::size_t writes = 0;
        std::optional<event::EditEvent> only_event;
        std::size_t depth = 0;

    private:
        Interpreter& interpreter_;
        bool writable_;
        bool allow_hidden_;
        std::optional<Result> failure_;
    };

    CommandResult commit_command_result(CommandResult result, FlowSession& flow);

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
        std::unordered_map<Id, std::size_t> by_node;
        TypeMap<std::size_t> by_id;
    };

    struct ResolvedTypedTarget {
        ir::TypeId target_type;
        std::optional<ir::Entity> target;
        std::optional<ir::Entity> parent;
    };

    using TypedTargetResult = std::variant<ResolvedTypedTarget, Result>;

    // A complete, independently built registration image. PluginRuntime prepares one
    // copy, then swaps it in only after every command and callback has been validated.
    struct RegistrationState {
        std::vector<DataRegistration> data;
        TypeMap<std::size_t> data_by_type;
        std::unordered_map<ProjectionSelector, std::size_t,
                           ProjectionSelectorHash>
            projection_by_selector;
        TypeMap<TypeHandlers> handlers_by_type;
        std::vector<BriefRegistration> briefs;
        std::vector<std::string> warnings;
    };

    [[nodiscard]] RegistrationState registration_state() const;
    void publish_registration(RegistrationState state) noexcept;
    static void merge_registration(RegistrationState& state,
                                   DataPluginSet& staged,
                                   const std::string& source);
    static void merge_registration(RegistrationState& state,
                                   OperationPluginSet& staged,
                                   const std::string& source);
    static void merge_registration(RegistrationState& state,
                                   BriefPluginSet& staged,
                                   const std::string& source);

    Result dispatch_in_transaction(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_context(const ir::Operation& operation);
    Result dispatch_root_transaction(const ir::Operation& operation);
    Result commit_root_transaction(Result result, FlowSession& flow);
    Result dispatch_typed(const ir::Operation& operation, FlowSession& flow);
    TypedTargetResult resolve_typed_target(const ir::Operation& operation,
                                           const ProjectionIndex& index);
    Result invoke_typed_handler(const ir::Operation& operation,
                                FlowSession& flow,
                                const ResolvedTypedTarget& resolved);
    Result dispatch_core(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_primitive(const ir::Operation& operation, FlowSession& flow);
    Result dispatch_show(const ir::Show& show, FlowSession& flow);
    Result dispatch_brief(const ir::Brief& brief, FlowSession& flow);
    Result dispatch_intent(const Intent& intent, FlowSession& flow, bool counts_as_write,
                           bool allow_hidden);
    std::optional<Result> hidden_reference(const Intent& intent);
    void record_write(const Outcome& outcome, FlowSession& flow);
    Result dispatch_children(const ir::ShowChildren& children,
                             const Intent& intent);
    Result dispatch_primitive_property(const ir::PropertyRef& property, FlowSession& flow);
    Result dispatch_write_property(const ir::WriteProperty& property, FlowSession& flow);
    Result dispatch_model_kind(const ir::WriteProperty& property, Id node,
                               FlowSession& flow);
    std::optional<Id> property_node(const ir::PropertyRef& property,
                                    bool allow_hidden);
    Result dispatch_read_property(const ir::PropertyRef& property);
    Result execute_read(const ir::Operation& operation);
    Result from_backend(const Outcome& outcome);
    std::optional<Intent> translate_operation(const ir::Operation& operation);
    std::optional<NodeRef> backend_ref(const ir::EntityRef& reference) const;
    std::optional<Id> resolve_raw_entity(const ir::EntityRef& reference) const;
    std::expected<std::optional<Id>, ir::Failure> resolve_entity(
        const ir::EntityRef& reference, bool include_hidden = false);
    std::optional<Id> direct_node(std::string_view id) const;
    std::optional<NodeView> backend_node(Id node);
    std::vector<Id> backend_children(Id node);
    std::expected<const ProjectionIndex*, ir::Failure> projection_index();
    std::expected<ProjectionIndex, ir::Failure> build_index();
    void invalidate_projection() { projection_cache_.reset(); }
    std::expected<ProjectedEntity, ir::Failure> project_entity(
        Id node, const Node& payload, const ir::Entity& standard,
        ProjectorFlow& session);
    ir::Entity standard_projection(Id node);
    ir::Entity standard_projection(Id node, const Node& payload);
    std::optional<ir::Value> standard_property(Id node, std::string_view name);
    std::expected<std::optional<ir::Entity>, ir::Failure> entity_for(Id node);
    std::optional<ir::Entity> parent_entity(const ProjectionIndex& index, Id node);
    std::generator<std::string> brief_fragments(const ir::Entity& entity);
    std::expected<std::string, ir::Failure> project_brief(Id node,
                                                          bool raw = false);
    std::expected<ir::NodeView, ir::Failure> project_show(Id node);
    ir::NodeView project_raw_show(Id node);
    std::expected<ir::ChildrenView, ir::Failure> project_children(Id node);
    ir::ChildrenView project_raw_children(Id node);
    std::optional<Id> visible_node(const ProjectionIndex& index,
                                   const ir::EntityRef& reference);

    ir::Report translate_event(const Event& event) const;
    ir::HistoryView translate_history(const HistoryView& history) const;
    ir::Failure translate_refusal(const Refusal& refusal, ResultKind kind) const;
    ir::ResultValue project_view(const View& view);
    ir::ResultValue project_children_view(const ChildrenView& view);
    ir::ResultValue project_node_view(const NodeView& view);

    Planner& planner_;
    std::vector<DataRegistration> data_;
    TypeMap<std::size_t> data_by_type_;
    std::unordered_map<ProjectionSelector, std::size_t,
                       ProjectionSelectorHash>
        projection_by_selector_;
    std::optional<ProjectionIndex> projection_cache_;
    TypeMap<TypeHandlers> handlers_by_type_;
    std::vector<BriefRegistration> briefs_;
    std::vector<std::string> warnings_;
};

}  // namespace svg_editor::interpreter
