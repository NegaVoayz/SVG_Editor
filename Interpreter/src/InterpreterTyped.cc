#include "Interpreter.hh"

#include <exception>
#include <optional>
#include <string>
#include <variant>

#include "InterpreterHelpers.hh"

namespace svg_editor::interpreter {

using namespace support;

namespace {

std::optional<ir::EntityRef> target_reference(
    const ir::Operation& operation) {
    return std::visit(TargetReference{}, operation);
}

Result missing_entity(std::string_view id) {
    return Result{
        ir::ResultKind::Unknown,
        ir::Failure{"", "missing-entity",
                    "no such shape: " + quote_if_needed(id)}};
}

}  // namespace

Result Interpreter::dispatch_typed(const ir::Operation& operation,
                                   FlowSession& flow) {
    const auto index = projection_index();
    if (!index) {
        return Result{index.error().kind, ir::Failure{index.error()}};
    }
    TypedTargetResult target = resolve_typed_target(operation, **index);
    if (const auto* failure = std::get_if<Result>(&target)) return *failure;
    const ResolvedTypedTarget& resolved =
        std::get<ResolvedTypedTarget>(target);
    return invoke_typed_handler(operation, flow, resolved);
}

Result Interpreter::invoke_typed_handler(
    const ir::Operation& operation, FlowSession& flow,
    const ResolvedTypedTarget& resolved) {
    const auto located = handlers_by_type_.find(resolved.target_type);
    if (located == handlers_by_type_.end()) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{resolved.target_type, "unsupported-operation",
                        "no operation plugin for type " +
                            resolved.target_type}};
    }
    const TypeHandlers& handlers = located->second;
    const ir::OperationKind kind = ir::operation_kind(operation);
    const auto found = handlers.operations.find(kind);
    if (found == handlers.operations.end()) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{handlers.plugin_id, "unsupported-operation",
                        "type " + resolved.target_type +
                            " does not support " +
                            std::string{operation_name(kind)}}};
    }

    IntentSession intents{*this, flow};
    try {
        TargetContext context{resolved.target_type, resolved.target,
                              resolved.parent};
        Result result =
            found->second(kind, operation, context, intents);
        if (intents.has_failure()) return intents.failure();
        return result;
    } catch (const std::exception& error) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{handlers.plugin_id, "exception", error.what()}};
    } catch (...) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{handlers.plugin_id, "exception",
                        "operation translation failed"}};
    }
}

Interpreter::TypedTargetResult Interpreter::resolve_typed_target(
    const ir::Operation& operation, const ProjectionIndex& index) {
    if (const auto* group = std::get_if<ir::Group>(&operation)) {
        for (const ir::EntityRef& node : group->nodes) {
            if (!visible_node(index, node)) return missing_entity(node.id);
        }
        return ResolvedTypedTarget{"svg:g", std::nullopt, std::nullopt};
    }

    const std::optional<ir::EntityRef> reference =
        target_reference(operation);
    if (!reference) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "invalid-operation",
                        "operation has no target entity"}};
    }
    const auto resolved = resolve_entity(*reference);
    if (!resolved) return Result{resolved.error().kind,
                                 ir::Failure{resolved.error()}};
    if (!*resolved) return missing_entity(reference->id);

    const auto projected = entity_for(**resolved);
    if (!projected) return Result{projected.error().kind,
                                 ir::Failure{projected.error()}};
    if (!*projected) return missing_entity(reference->id);
    if (const auto* add = std::get_if<ir::AddTo>(&operation)) {
        if (!visible_node(index, add->node)) return missing_entity(add->node.id);
    }

    ir::Entity target = **projected;
    if (target.id.empty()) {
        target.id = reference->id.empty() ? std::string{"svg"} : reference->id;
    }
    return ResolvedTypedTarget{
        target.type, std::move(target), parent_entity(index, **resolved)};
}

Result Interpreter::dispatch_primitive(const ir::Operation& operation,
                                       FlowSession& flow) {
    if (const auto* show = std::get_if<ir::Show>(&operation)) {
        return dispatch_show(*show, flow);
    }
    if (const auto* brief = std::get_if<ir::Brief>(&operation)) {
        return dispatch_brief(*brief, flow);
    }
    if (const auto* read = std::get_if<ir::ReadProperty>(&operation)) {
        return dispatch_primitive_property(read->property, flow);
    }
    if (const auto* write = std::get_if<ir::WriteProperty>(&operation)) {
        return dispatch_write_property(*write, flow);
    }
    return dispatch_core(operation, flow);
}

Result Interpreter::dispatch_show(const ir::Show& show, FlowSession& flow) {
    if (!planner_.has_document()) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "no-document",
                                  "no document. use 'init' or 'read' first"}};
    }
    std::optional<Id> node;
    if (show.raw) {
        node = resolve_raw_entity(show.node);
    } else {
        const auto resolved = resolve_entity(show.node, flow.allow_hidden());
        if (!resolved) return Result{resolved.error().kind,
                                     ir::Failure{resolved.error()}};
        node = *resolved;
    }
    if (!node) return missing_entity(show.node.id);
    const std::optional<NodeView> shown = backend_node(*node);
    if (!shown) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "internal",
                                  "backend did not return the shown node"}};
    }
    if (show.raw) {
        return Result{ir::ResultKind::View,
                      ir::View{project_raw_show(shown->node)}};
    }
    const auto projected = project_show(shown->node);
    if (!projected) return Result{projected.error().kind,
                                 ir::Failure{projected.error()}};
    return Result{ir::ResultKind::View, ir::View{*projected}};
}

Result Interpreter::dispatch_brief(const ir::Brief& brief, FlowSession& flow) {
    if (!planner_.has_document()) {
        return Result{ir::ResultKind::Unknown,
                      ir::Failure{"", "no-document",
                                  "no document. use 'init' or 'read' first"}};
    }
    std::optional<Id> node;
    if (brief.raw) {
        node = resolve_raw_entity(brief.node);
    } else {
        const auto resolved = resolve_entity(brief.node, flow.allow_hidden());
        if (!resolved) return Result{resolved.error().kind,
                                     ir::Failure{resolved.error()}};
        node = *resolved;
    }
    if (!node) return missing_entity(brief.node.id);
    const auto text = project_brief(*node, brief.raw);
    if (!text) return Result{text.error().kind, ir::Failure{text.error()}};
    return Result{ir::ResultKind::View,
                  ir::View{ir::BriefView{brief.node, *text}}};
}

Result Interpreter::dispatch_core(const ir::Operation& operation,
                                  FlowSession& flow) {
    const std::optional<Intent> intent = translate_operation(operation);
    if (!intent) {
        return Result{
            ir::ResultKind::Unknown,
            ir::Failure{"", "invalid-operation",
                        "operation could not be translated to backend work"}};
    }
    return dispatch_intent(*intent, flow,
                           ir::operation_access(operation) != ir::Access::Read,
                           flow.allow_hidden());
}

}  // namespace svg_editor::interpreter
