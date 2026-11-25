#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Document.hh"
#include "Editor.hh"
#include "FileSystem.hh"
#include "Intent.hh"
#include "Outcome.hh"
#include "Planner.hh"

namespace {

int failures = 0;

#define CHECK(condition)                                                                        \
    do {                                                                                        \
        if (!(condition)) {                                                                     \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition);                            \
            ++failures;                                                                         \
        }                                                                                       \
    } while (false)

LengthPercentage units(float value) {
    return Length{value, Length::Unit::UserUnit};
}

CreateGroup group(std::string id) {
    return CreateGroup{std::move(id), RootRef{}, false};
}

CreateRect rect(std::string id, const NodeRef& parent) {
    return CreateRect{std::move(id), units(0), units(0), units(10), units(10), std::nullopt, parent, true};
}

CreateText text(std::string id, const NodeRef& parent) {
    return CreateText{std::move(id), units(5), units(6), "hello", parent, true};
}

}  // namespace

int main() {
    Document document;
    Editor editor{document};
    FileSystem files{document};
    Planner planner{document, editor, files};

    CHECK(planner.dispatch(Init{}).ok());
    const std::size_t baseline = document.position();

    const std::array<TreeChangeIntent, 3> plan{{
        Create{group("bundle")},
        Create{rect("bundle-rect", SvgIdRef{"bundle"})},
        Create{text("bundle-text", SvgIdRef{"bundle"})},
    }};
    const Outcome applied = planner.dispatch_batch(plan, "created bundle");
    CHECK(applied.ok());
    CHECK(applied.kind == Kind::Change);
    CHECK(std::holds_alternative<Event>(applied.result));
    if (std::holds_alternative<Event>(applied.result)) {
        const Event& outcome_event = std::get<Event>(applied.result);
        CHECK(std::holds_alternative<event::PluginTransaction>(outcome_event));
        if (std::holds_alternative<event::PluginTransaction>(outcome_event)) {
            const event::PluginTransaction& event =
                std::get<event::PluginTransaction>(outcome_event);
            CHECK(event.summary == "created bundle");
            CHECK(event.steps == 3);
        }
    }
    CHECK(document.position() == baseline + 1);

    const std::optional<Id> bundle = document.find("bundle");
    const std::optional<Id> bundle_rect = document.find("bundle-rect");
    const std::optional<Id> bundle_text = document.find("bundle-text");
    CHECK(bundle.has_value());
    CHECK(bundle_rect.has_value());
    CHECK(bundle_text.has_value());
    if (bundle && bundle_rect && bundle_text) {
        const std::vector<Id> children = document.children(*bundle);
        CHECK(children.size() == 2);
        if (children.size() == 2) {
            CHECK(children[0] == *bundle_rect);
            CHECK(children[1] == *bundle_text);
        }
        CHECK(document.parent(*bundle_rect) == bundle);
        CHECK(document.parent(*bundle_text) == bundle);
    }

    const Outcome undone = planner.dispatch(Undo{});
    CHECK(undone.ok());
    CHECK(std::holds_alternative<Event>(undone.result));
    if (std::holds_alternative<Event>(undone.result) &&
        std::holds_alternative<event::Undone>(std::get<Event>(undone.result))) {
        const std::optional<event::EditEvent> original =
            std::get<event::Undone>(std::get<Event>(undone.result)).original;
        CHECK(original.has_value());
        if (original) {
            CHECK(std::holds_alternative<event::PluginTransaction>(*original));
            if (std::holds_alternative<event::PluginTransaction>(*original)) {
                CHECK(std::get<event::PluginTransaction>(*original).summary == "created bundle");
            }
        }
    }
    CHECK(!document.find("bundle").has_value());

    const Outcome redone = planner.dispatch(Redo{});
    CHECK(redone.ok());
    CHECK(document.find("bundle-text").has_value());

    // The second create duplicates the first staged id and must take the first create
    // with it when the transaction rolls back.
    const std::size_t before_failure = document.position();
    const std::array<TreeChangeIntent, 2> failing{{
        Create{group("temporary")},
        Create{rect("temporary", RootRef{})},
    }};
    const Outcome refused_batch = planner.dispatch_batch(failing, "must fail");
    CHECK(!refused_batch.ok());
    CHECK(std::holds_alternative<fault::DuplicateId>(refused_batch.refusal()));
    CHECK(document.position() == before_failure);
    CHECK(!document.find("temporary").has_value());

    return failures == 0 ? 0 : 1;
}
