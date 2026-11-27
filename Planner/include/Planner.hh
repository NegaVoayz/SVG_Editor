#pragma once

#include <span>
#include <generator>
#include <string>
#include <utility>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "Exhaustive.hh"
#include "FileSystem.hh"
#include "Intent.hh"
#include "Outcome.hh"
#include "View.hh"

// The Planner decides what one instruction means, and nothing else:
//
//   - a view reads the document through Model's viewing API and reports;
//   - a change goes to the Editor, which turns it into a tree transaction;
//   - a context change goes to FileSystem, which owns file syntax, paths and the
//     history baseline.
//
// The route is a specialization per intent, and the primary template below is a
// build error: an instruction with no route cannot be forgotten, only not written.
class Planner {
public:
    Planner(Document& document, Editor& editor, FileSystem& filesystem);

    template<svg_editor::intent::ChangeIntent Intent>
    Outcome dispatch(const Intent& intent) {
        return change(intent);
    }
    template<svg_editor::intent::FileIntent Intent>
    Outcome dispatch(const Intent& intent) {
        return context(intent);
    }
    template<svg_editor::intent::ReadIntent Intent>
    Outcome dispatch(const Intent& intent) {
        return handle(intent);
    }

    template<svg_editor::intent::TreeIntent Intent>
    Outcome dispatch_staged(const Intent& intent) {
        return editor_.stage(intent);
    }
    template<svg_editor::intent::ChangeIntent Intent>
        requires (!svg_editor::intent::TreeIntent<Intent>)
    Outcome dispatch_staged(const Intent& intent) {
        return editor_.stage(intent);
    }
    template<svg_editor::intent::ReadIntent Intent>
    Outcome dispatch_staged(const Intent& intent) {
        return handle(intent);
    }
    template<svg_editor::intent::FileIntent Intent>
    Outcome dispatch_staged(const Intent&) {
        return refused(Kind::Context, fault::PluginError{
            "", "file operations cannot run inside a tree transaction"});
    }

    void begin_transaction() { editor_.begin_transaction(); }
    void commit_transaction(event::EditEvent event, std::size_t steps) {
        editor_.commit_transaction(std::move(event), steps);
    }
    void rollback_transaction() { editor_.rollback_transaction(); }
    [[nodiscard]] bool transaction_open() const { return editor_.transaction_open(); }

    [[nodiscard]] bool has_document() const { return editor_.has_document(); }
    [[nodiscard]] Id root() const { return editor_.root(); }
    [[nodiscard]] std::optional<Node> node(Id id) const { return editor_.view_node(id); }
    [[nodiscard]] std::generator<Id> children(Id parent) const {
        return editor_.view_children(parent);
    }
    [[nodiscard]] std::optional<Id> parent(Id node) const {
        return editor_.view_parent(node);
    }
    [[nodiscard]] std::optional<Id> find(std::string_view svg_id) const {
        return editor_.view_find(svg_id);
    }
    [[nodiscard]] Transform transform(Id node) const {
        return editor_.view_transform(node);
    }
    [[nodiscard]] std::size_t element_count() const {
        return editor_.view_element_count();
    }

private:
    // Every instruction that is a change goes to the Editor, and which instructions
    // those are is what ChangeIntent holds - so the compiler answers it from the type
    // and no instruction is listed here twice. An instruction that is not a change has
    // to have a route of its own below, and one that has neither reaches the build
    // error, which names its type.
    template<typename T>
    Outcome handle(const T&) {
        static_assert(always_false<T>,
                      "the Planner has no route for this intent");
        return refused(Kind::Unknown, fault::InternalError{});
    }

    Outcome handle(const ShowChildren& intent);
    Outcome handle(const Show& intent);
    Outcome handle(const HasChanged& intent);
    Outcome handle(const ShowHistory& intent);

    template<typename T>
    Outcome change(const T& intent) {
        if (!document_.has_document()) return no_document(Kind::Change);
        return editor_.translate(intent);
    }

    template<typename T>
    Outcome context(const T& intent) {
        const Outcome outcome = filesystem_.translate(intent);
        // Directory queries are file-level reads, not context changes. Only the
        // context outcomes can have moved the document's history baseline.
        if (outcome.ok() && outcome.kind != Kind::View) {
            editor_.refresh_history();
        }
        return outcome;
    }

    Document& document_;
    Editor& editor_;
    FileSystem& filesystem_;
};
