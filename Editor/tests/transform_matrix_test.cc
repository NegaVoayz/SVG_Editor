// Transform storage: a node carries one affine matrix, an edit pre-multiplies it, and undo
// only changes the node record back to the matrix it held before.
#include <cmath>
#include <cstdio>
#include <optional>

#include "Document.hh"
#include "SVGNode.hh"

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

LengthPercentage user_units(float value) { return Length{value, Length::Unit::UserUnit}; }

Node group() {
    SVGNode element;
    element.identity_attr = IdentityAttr{"g", ""};
    element.data = Container{ChildAttr{}, Container::Group{}};
    return Node{std::move(element)};
}

void set_transform(Document& document, Id node, const Transform& transform) {
    std::optional<Node> payload = document.node(node);
    std::get<SVGNode>(*payload).transform_attr.transform = transform;
    Transaction edit = document.transaction();
    edit.update(node, std::move(*payload));
    edit.commit();
}

bool near(float left, float right) { return std::fabs(left - right) <= 1.0e-5F; }

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

namespace {

Id append_group(Document& document) {
    Id layer = no_id;
    Transaction edit = document.transaction();
    layer = edit.append_child(document.root(), group());
    edit.commit();
    return layer;
}

void check_composition(Document& document, Id layer) {
    CHECK(is_identity(document.transform(layer)));

    set_transform(document, layer, translated(user_units(2), user_units(3)));
    CHECK(transform_text(document.transform(layer)) == "translate(2 3)");

    // A second move is composed into the matrix, so two translations become one total.
    set_transform(document, layer, *compose(translated(user_units(1), user_units(1)), document.transform(layer)));
    CHECK(transform_text(document.transform(layer)) == "translate(3 4)");

    // A scale in front of the translation scales the translation too, as
    // scale(2) translate(...) means in SVG.
    set_transform(document, layer, *compose(scaled(2.0F, 2.0F), document.transform(layer)));
    CHECK(transform_text(document.transform(layer)) == "translate(6 8) scale(2 2)");

    // Undo moves the node back to the older matrix; redo finds the newer one again.
    document.undo();
    CHECK(transform_text(document.transform(layer)) == "translate(3 4)");
    document.redo();
    CHECK(transform_text(document.transform(layer)) == "translate(6 8) scale(2 2)");
}

Transform written_transform() {
    // A whole list is composed into one matrix, including repeated kinds and a rotate centre.
    Transform written;
    for (const Transform& step :
         {scaled(2.0F, 2.0F), *rotation_about(30.0F, user_units(10), user_units(20)), skewed_x(15.0F),
          skewed_y(-5.0F), rotated(45.0F)}) {
        written = *compose(written, step);
    }
    return written;
}

void check_decomposition(Document& document, Id layer, const Transform& written) {
    set_transform(document, layer, written);
    CHECK(!is_identity(document.transform(layer)));
    CHECK(near(document.transform(layer).a, 0.8789602F));
    CHECK(near(document.transform(layer).b, 1.9975927F));
    CHECK(near(document.transform(layer).c, -1.6368350F));
    CHECK(near(document.transform(layer).d, 0.8308344F));

    // A rolled-back edit leaves the matrix alone.
    {
        Transaction edit = document.transaction();
        std::optional<Node> payload = document.node(layer);
        std::get<SVGNode>(*payload).transform_attr.transform =
            *compose(translated(user_units(9), user_units(9)), written);
        edit.update(layer, std::move(*payload));
    }
    CHECK(near(document.transform(layer).a, 0.8789602F));

    set_transform(document, layer, Transform{});
    CHECK(is_identity(document.transform(layer)));
}

void check_decomposed_text() {
    // Both decompositions are exact. The shorter rendering wins, so a skew stays a single
    // skew step instead of expanding into a rotate/scale/skew form with the other axis.
    const TransformParts skew_x = decomposed_with_x(skewed_x(15.0F));
    const TransformParts skew_y = decomposed_with_y(skewed_x(15.0F));
    CHECK(skew_x.skew_axis == SkewAxis::X);
    CHECK(skew_y.skew_axis == SkewAxis::Y);
    CHECK(std::fabs(skew_y.skew) < std::fabs(skew_x.skew));
    CHECK(decomposed(skewed_x(15.0F)).skew_axis == SkewAxis::X);
    CHECK(transform_text(skewed_x(15.0F)) == "skewX(15)");
    CHECK(decomposed(skewed_y(-5.0F)).skew_axis == SkewAxis::Y);
    CHECK(transform_text(skewed_y(-5.0F)) == "skewY(-5)");
    CHECK(transform_text(skewed_y(15.0F)) == "skewY(15)");
}

void check_suppression() {
    // Suppression is relative to the matrix scale. A component at a few float ulps is
    // noise and is omitted, while a genuinely small transform remains visible.
    const float one_ulp = std::nextafter(1.0F, 2.0F);
    CHECK(transform_text(matrix_transform(1.0, 0.0, 0.0, static_cast<double>(one_ulp), 0.0, 0.0)).empty());
    const Transform noisy_translation = translated(user_units(200.0F), user_units(1.0F / 131072.0F));
    CHECK(transform_text(noisy_translation) == "translate(200 0)");
    CHECK(svg_text(noisy_translation) == "translate(200 0)");

    const Transform micro_translation = translated(user_units(0.000001F), user_units(0.0F));
    CHECK(!is_identity(micro_translation));
    CHECK(transform_text(micro_translation) == "translate(0.000001 0)");
    CHECK(svg_text(micro_translation) == "translate(1e-06 0)");
    CHECK(transform_text(translated(user_units(1.0F), user_units(0.000001F))) == "translate(1 0.000001)");
    CHECK(transform_text(rotated(0.0005F)) == "rotate(0.0005)");
    CHECK(svg_text(rotated(0.0005F)).starts_with("rotate("));
}

}  // namespace

int main() {
    Document document;
    document.reset(Unset{}, Unset{});
    const Id layer = append_group(document);
    const Transform written = written_transform();
    check_composition(document, layer);
    check_decomposition(document, layer, written);
    check_decomposed_text();
    check_suppression();

    if (failures != 0) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::puts("transform matrix tests passed");
    return 0;
}
