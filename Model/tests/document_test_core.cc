#include "document_test_shared.hh"

#include <charconv>
#include <limits>
#include <string_view>

namespace document_test {

namespace {

bool holds_element(const std::optional<Node>& payload) {
    return payload && std::holds_alternative<SVGNode>(*payload);
}

bool present_text(const MaybeLengthPercentage& value,
                  std::string_view expected) {
    const std::optional<LengthPercentage> present =
        present_length_percentage(value);
    return present && to_text(*present) == expected;
}

}  // namespace

void check_number_formatting() {
    CHECK(number_text(1.0F / 3.0F) == "0.333333");
    CHECK(number_text(1.234567F) == "1.234567");
    CHECK(number_text(1234567.89F) == "1234567.875");
    CHECK(number_text(0.3F) == "0.3");
    CHECK(number_text(5.0F) == "5");
    CHECK(number_text(-0.0F) == "0");
    CHECK(number_text(1.0e-7F) == exact_number_text(1.0e-7F));
    CHECK(number_text(-5.0e-7F) == exact_number_text(-5.0e-7F));

    const float values[] = {
        1.0e-7F, 5.0e-7F, 1.0e-6F, -0.0F, 0.3F, 1234567.89F, 1.0e20F,
        std::numeric_limits<float>::max()};
    for (const float expected : values) {
        const std::string text = exact_number_text(expected);
        float parsed = 0.0F;
        const std::from_chars_result result =
            std::from_chars(text.data(), text.data() + text.size(), parsed);
        CHECK(result.ec == std::errc{});
        CHECK(result.ptr == text.data() + text.size());
        CHECK(parsed == expected);
    }
    CHECK(exact_number_text(-0.0F) == "0");
    CHECK(exact_number_text(1.0e-7F) != "0");
    CHECK(exact_number_text(1.0e20F).size() < 16);
}

void check_initial_document() {
    Document document;
    CHECK(!document.has_document());
    CHECK(document.root() == no_id);
    CHECK(child_ids(document, no_id).empty());
    CHECK(document.depth() == 0);
    CHECK(!document.can_undo());
    CHECK(throws([&] { static_cast<void>(document.transaction()); }));
    document.reset(Unset{}, Unset{});
    const Id root = document.root();
    CHECK(document.undo_barred_by_io());
    CHECK(root != no_id);
    const std::optional<Node> payload = document.node(root);
    CHECK(holds_element(payload));
    CHECK(document.has_node(root));
    CHECK(!document.has_node(no_id));
    CHECK(child_ids(document, root).empty());
    CHECK(document.element_count() == 0);

    const std::optional<Container::SVG> canvas = canvas_of(document);
    CHECK(canvas.has_value());
    if (!canvas) return;
    CHECK(present_text(canvas->width, "800"));
    CHECK(present_text(canvas->height, "600"));
}

void check_name_overlay() {
    Document document;
    document.reset(Unset{}, Unset{});
    const Id root = document.root();
    {
        Transaction edit = document.transaction();
        const Id staged = edit.append_child(root, group("staged"));
        CHECK(edit.find("staged") == staged);
        edit.update(staged, group("staged-renamed"));
        CHECK(!edit.find("staged").has_value());
        CHECK(edit.find("staged-renamed") == staged);
        edit.erase(staged);
        CHECK(!edit.find("staged-renamed").has_value());
    }
    CHECK(!document.find("staged-renamed").has_value());
    {
        Transaction edit = document.transaction();
        static_cast<void>(edit.append_child(root, group("first")));
        CHECK(throws([&] {
            static_cast<void>(edit.append_child(root, group("first")));
        }));
    }
    CHECK(!document.find("first").has_value());
}

void check_commit_and_versions() {
    Document document;
    document.reset(Unset{}, Unset{});
    const Id root = document.root();
    Id first = no_id;
    Id second = no_id;
    {
        Transaction edit = document.transaction();
        CHECK(edit.empty());
        first = edit.append_child(root, group("first"));
        CHECK(!edit.empty());
        second = edit.append_child(root, group("second"));
        edit.commit();
    }
    CHECK(child_ids(document, root) == std::vector<Id>({first, second}));
    CHECK(document.find("second") == second);
    CHECK(!document.has_previous_version(first));
    CHECK(!document.has_previous_version(second));
    CHECK(document.has_previous_version(root));
    CHECK(document.element_count() == 2);
    CHECK(document.depth() == 1);
    CHECK(document.position() == 1);
}

void check_undo_redo() {
    Document document;
    document.reset(Unset{}, Unset{});
    const Id root = document.root();
    Id first = no_id;
    Id inner = no_id;
    {
        Transaction edit = document.transaction();
        first = edit.append_child(root, group("first"));
        inner = edit.append_child(first, group("inner"));
        edit.update(inner, group("renamed"));
        edit.commit();
    }
    CHECK(document.find("renamed") == inner);
    const TouchedNodes undone = document.undo();
    CHECK(child_ids(document, first).empty());
    CHECK(document.can_redo());
    CHECK(kind_of(undone, first) == TouchedKind::Remove);
    CHECK(kind_of(undone, inner) == TouchedKind::Remove);
    const TouchedNodes redone = document.redo();
    CHECK(child_ids(document, first).size() == 1);
    CHECK(kind_of(redone, first) == TouchedKind::Insert);
    CHECK(kind_of(redone, inner) == TouchedKind::Insert);
}

void check_transaction_cleanup() {
    Document document;
    document.reset(Unset{}, Unset{});
    const Id root = document.root();
    const std::size_t baseline_depth = document.depth();
    {
        Transaction edit = document.transaction();
        edit.append_child(root, group("never"));
    }
    CHECK(!document.find("never").has_value());
    CHECK(document.depth() == baseline_depth);
    {
        Transaction edit = document.transaction();
        CHECK(throws([&] { edit.erase(root); }));
    }
    CHECK(child_ids(document, root).empty());
    {
        Transaction edit = document.transaction();
        edit.append_child(root, group("after-failure"));
        edit.commit();
    }
    CHECK(document.find("after-failure").has_value());
}

}  // namespace document_test
