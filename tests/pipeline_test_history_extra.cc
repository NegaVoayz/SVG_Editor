#include "pipeline_test_shared.hh"

namespace pipeline_test {

void advance_rect(Planner& planner) {
    for (std::size_t step = 1; step <= Editor::default_history_limit + 5; ++step) {
        CHECK(planner
                  .dispatch(Move{SvgIdRef{"r"},
                                 units(static_cast<float>(step)), units(0)})
                  .ok());
    }
}

void check_default_checkout(Planner& planner, CommitId baseline) {
    const Outcome checkout = planner.dispatch(Checkout{baseline});
    CHECK(happened_with<event::CheckedOut>(checkout));
    if (!happened_with<event::CheckedOut>(checkout)) return;
    const event::CheckedOut& event = std::get<event::CheckedOut>(checkout.event());
    CHECK(event.timeline.limit == Editor::default_history_limit);
    CHECK(event.timeline.entries.get().size() ==
          Editor::default_history_limit + 6);
}

void test_history_default_cap() {
        Document capped_document;
        Editor capped_editor(capped_document);
        FileSystem capped_file_system(capped_document);
        Planner capped_planner(capped_document, capped_editor, capped_file_system);
        CHECK(capped_planner.dispatch(Init{}).ok());
        const CommitId baseline = capped_document.commit_id();
        CHECK(capped_planner
                  .dispatch(CreateRect{"r", units(0), units(0), units(1), units(1), std::nullopt})
                  .ok());
        advance_rect(capped_planner);

        const Outcome capped = capped_planner.dispatch(ShowHistory{});
        CHECK(capped.ok());
        if (std::holds_alternative<HistoryView>(capped.view())) {
            const HistoryView& history = std::get<HistoryView>(capped.view());
            const event::HistoryCursor& cursor = history.cursor.get();
            const event::HistoryEntries& entries = history.entries.get();
            CHECK(cursor.baseline == baseline);
            CHECK(cursor.head == capped_document.commit_id());
            CHECK(cursor.depth == Editor::default_history_limit + 6);
            CHECK(history.limit == Editor::default_history_limit);
            CHECK(entries.size() == Editor::default_history_limit + 6);
            if (!entries.empty()) {
                CHECK(entries.front().position == 1);
                CHECK(entries.back().position == 26);
            }
        }

        check_default_checkout(capped_planner, baseline);
}

NodeRef history_ref(std::string_view id) {
    if (id == "svg") return NodeRef{RootRef{}};
    return NodeRef{SvgIdRef{std::string{id}}};
}

void check_changed(Planner& planner, NodeRef reference) {
    const Outcome change = planner.dispatch(HasChanged{reference});
    CHECK(change.ok());
    if (std::holds_alternative<ChangeView>(change.view())) {
        CHECK(std::get<ChangeView>(change.view()).changed);
    }
}

void check_changed_nodes(Planner& planner) {
    for (const std::string_view id :
         {"first-child", "second-child", "svg"}) {
        check_changed(planner, history_ref(id));
    }
}

void test_history_structural_change() {
        Document edge_document;
        Editor edge_editor(edge_document);
        FileSystem edge_files(edge_document);
        Planner edge_planner(edge_document, edge_editor, edge_files);
        CHECK(edge_planner.dispatch(Init{}).ok());
        CHECK(edge_planner
                  .dispatch(CreateGroup{"first-child"})
                  .ok());
        CHECK(edge_planner
                  .dispatch(CreateGroup{"second-child"})
                  .ok());
        CHECK(edge_planner.dispatch(Front{SvgIdRef{"first-child"}}).ok());

        check_changed_nodes(edge_planner);

        edge_document.clear_history();
        const Outcome baseline =
            edge_planner.dispatch(HasChanged{SvgIdRef{"first-child"}});
        CHECK(baseline.ok());
        if (std::holds_alternative<ChangeView>(baseline.view())) {
            CHECK(!std::get<ChangeView>(baseline.view()).changed);
        }

        CHECK(edge_planner.dispatch(Delete{SvgIdRef{"first-child"}}).ok());
        CHECK(refused_with<fault::MissingShape>(
            edge_planner.dispatch(HasChanged{SvgIdRef{"first-child"}})));
}

}  // namespace pipeline_test
