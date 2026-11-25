#pragma once

#include <span>
#include <string>
#include <variant>
#include <vector>

#include "InterpreterApi.hh"
#include "Outcome.hh"
#include "Planner.hh"

class Document;

namespace svg_editor::interpreter {

using FrontendView =
    std::variant<ir::TreeView, ir::NodeView, HistoryView, ZoomView, PluginText>;

struct Result {
    Kind kind = Kind::Unknown;
    std::variant<FrontendView, Event, Refusal, ir::Report, ir::Failure> result;

    [[nodiscard]] bool ok() const {
        return !std::holds_alternative<Refusal>(result) &&
               !std::holds_alternative<ir::Failure>(result);
    }
};

class Interpreter {
public:
    Interpreter(Document& document, Planner& planner);

    Interpreter(const Interpreter&) = delete;
    Interpreter& operator=(const Interpreter&) = delete;

    void merge(DataPluginSet& staged, const std::string& source);
    void merge(OperationPluginSet& staged, const std::string& source);

    [[nodiscard]] bool has_create_box() const;
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] bool has_type(std::string_view type_id) const;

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

    Result dispatch_intent(const Intent& intent);
    Result dispatch_create_box(const operation::CreateBox& intent);
    Result from_backend(const Outcome& outcome);
    ProjectionIndex build_index();
    ir::Entity project_node(Id node);
    ir::Entity standard_projection(Id node);
    std::optional<ir::Entity> parent_entity(const ProjectionIndex& index, Id node);
    ir::TreeView project_tree();
    ir::NodeView project_show(Id node);
    std::optional<Id> visible_node(const ProjectionIndex& index, const NodeRef& reference);

    Document& document_;
    Planner& planner_;
    std::vector<DataRegistration> data_;
    std::vector<OperationRegistration> operations_;
    CreateBoxFunction create_box_ = nullptr;
    std::vector<std::string> warnings_;
};

}  // namespace svg_editor::interpreter
