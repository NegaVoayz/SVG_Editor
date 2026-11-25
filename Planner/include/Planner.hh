#pragma once

#include <span>
#include <string>
#include <type_traits>

#include "Document.hh"
#include "Editor.hh"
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

    Outcome dispatch(const Intent& intent);

    // Plugin commands can combine several tree edits into one history entry. Routing the
    // batch through the Planner keeps Editor's transaction and document checks in one
    // place, just as a single change Intent does.
    Outcome dispatch_batch(std::span<const TreeChangeIntent> intents, std::string summary);

private:
    // Every instruction that is a change goes to the Editor, and which instructions
    // those are is what ChangeIntent holds - so the compiler answers it from the type
    // and no instruction is listed here twice. An instruction that is not a change has
    // to have a route of its own below, and one that has neither reaches the build
    // error, which names its type.
    template<typename T>
    Outcome handle(const T& intent) {
        if constexpr (std::is_constructible_v<ChangeIntent, T>) {
            if (!document_.has_document()) return no_document(Kind::Change);
            return editor_.translate(ChangeIntent{intent});
        } else if constexpr (std::is_constructible_v<FileIntent, T>) {
            const Outcome outcome = filesystem_.translate(FileIntent{intent});
            if (outcome.ok()) editor_.refresh_history();
            return outcome;
        } else {
            static_assert(false, "the Planner has no route for this intent");
            return refused(Kind::Unknown, fault::InternalError{});
        }
    }

    Document& document_;
    Editor& editor_;
    FileSystem& filesystem_;
    float zoom_ = 1.0F;
};
