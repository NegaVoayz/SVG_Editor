#include "svg_io_test_shared.hh"

namespace svg_io_test {

namespace {

Outcome open_full(Document& document) {
    const std::filesystem::path path = file_named("svg_io_full.svg");
    CHECK(write_text(path, full_svg));
    return open(document, path.string());
}

void check_root_canvas(const Document& document) {
    const std::optional<SVGNode> root = element_at(document, document.root());
    CHECK(root.has_value());
    if (!root) return;
    const Container& container = std::get<Container>(root->data);
    const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
    CHECK(to_text(*present_length_percentage(canvas.width)) == "320mm");
    CHECK(to_text(*present_length_percentage(canvas.height)) == "200mm");
    CHECK(canvas.xmlns == "http://www.w3.org/2000/svg");
    CHECK(canvas.view_box.has_value());
}

void check_layer(const Document& document, Id layer) {
    const std::optional<SVGNode> payload = element_at(document, layer);
    CHECK(payload.has_value());
    if (payload && payload->paint_attr.fill) {
        const Color& fill = std::get<Color>(*payload->paint_attr.fill);
        CHECK(std::get<Color::Named>(fill.specific).id ==
              Color::NamedColorId::Red);
    }
    if (payload && payload->paint_attr.stroke) {
        const auto* server =
            std::get_if<PaintServer>(&*payload->paint_attr.stroke);
        CHECK(server != nullptr);
        if (server != nullptr) {
            CHECK(server->url == "url(#paint)");
            CHECK(server->fallback.has_value());
        }
    }
    const Transform transform = document.transform(layer);
    CHECK(!is_identity(transform));
    CHECK(near(transform.a, 1.7789358F));
    CHECK(near(transform.b, 0.8250227F));
    CHECK(near(transform.c, -0.5358984F));
    CHECK(near(transform.d, 2.0F));
    CHECK(near(numeric_value(transform.e), 23.67949F, 1.0e-3F));
    CHECK(near(numeric_value(transform.f), -2.641016F, 1.0e-3F));
    CHECK(child_ids(document, layer).size() == 5);
}

void check_generated_names(const Document& document) {
    CHECK(named(document, "rect1").has_value());
    CHECK(named(document, "circle1").has_value());
    CHECK(named(document, "ellipse1").has_value());
    CHECK(named(document, "line1").has_value());
    CHECK(named(document, "polygon1").has_value());
    CHECK(named(document, "defs1").has_value());
    CHECK(named(document, "switch1").has_value());
    CHECK(named(document, "text1").has_value());
    CHECK(named(document, "small").has_value());
    CHECK(named(document, "along").has_value());
    const auto check_name = [&](std::string_view id, std::string_view name) {
        const std::optional<Id> node = named(document, id);
        CHECK(node.has_value());
        if (!node) return;
        const std::optional<SVGNode> payload = element_at(document, *node);
        CHECK(payload.has_value());
        if (payload) CHECK(element_name(*payload) == name);
    };
    check_name("rect1", "rect");
    check_name("layer", "g");
    check_name("small", "tspan");
    check_name("along", "textPath");
}

void check_polygon(const Document& document) {
    const std::optional<Id> polygon = named(document, "polygon1");
    CHECK(polygon.has_value());
    if (!polygon) return;
    const std::optional<SVGNode> payload = element_at(document, *polygon);
    CHECK(payload.has_value());
    if (!payload) return;
    CHECK(element_name(*payload) == "polygon");
    CHECK(payload->paint_attr.opacity == 0.5F);
    const auto* shape = std::get_if<Shape>(&payload->data);
    CHECK(shape != nullptr);
    if (shape == nullptr) return;
    const auto* points = std::get_if<Shape::Polygon>(&shape->specific);
    CHECK(points != nullptr && points->points.size() == 3);
    if (points != nullptr && points->points.size() == 3) {
        CHECK(std::get<Length>(points->points[2].x).value == 5.0F);
        CHECK(std::get<Length>(points->points[2].y).value == 10.0F);
    }
}

void check_empty_transform() {
    const auto path = file_named("svg_io_empty_transform.svg");
    CHECK(write_text(
        path,
        R"(<svg><g id="plain" transform=""/><g id="spaced" transform="   "/></svg>)"));
    Document document;
    CHECK(open(document, path.string()).ok());
    const std::optional<Id> plain = named(document, "plain");
    const std::optional<Id> spaced = named(document, "spaced");
    CHECK(plain.has_value() && spaced.has_value());
    if (plain) CHECK(is_identity(document.transform(*plain)));
    if (spaced) CHECK(is_identity(document.transform(*spaced)));
}

void check_composite_kind() {
    const auto path = file_named("svg_io_composite_kind.svg");
    CHECK(write_text(
        path,
        R"SVG(<svg><g id="status" data-kind="box"><rect id="status-rect" width="10" height="10"/></g></svg>)SVG"));
    Document document;
    CHECK(open(document, path.string()).ok());
    CHECK(save(document, path.string()).ok());
    CHECK(read_text(path).find("<g id=\"status\" data-kind=\"box\">") !=
          std::string::npos);
}

void check_text(const Document& document) {
    const std::optional<Id> text = named(document, "text1");
    CHECK(text.has_value());
    if (!text) return;
    std::string content;
    for (const Id child : document.children(*text)) {
        const std::optional<Node> payload = document.node(child);
        if (payload && std::holds_alternative<PlainText>(*payload)) {
            content += std::get<PlainText>(*payload).content;
        }
    }
    CHECK(content == "Hello & <SVG>");
    const std::optional<SVGNode> payload = element_at(document, *text);
    if (payload && std::holds_alternative<Text>(payload->data)) {
        const Text& value = std::get<Text>(payload->data);
        CHECK(value.common.text_anchor == Text::Anchor::Middle);
        CHECK(to_text(*present_length_percentage(value.common.font_size)) ==
              "12pt");
    }
}

}  // namespace

void check_full_document() {
    Document document;
    const Outcome opened = open_full(document);
    CHECK(opened.ok());
    if (opened.ok() && std::holds_alternative<event::Opened>(opened.event())) {
        const auto& assigned = std::get<event::Opened>(opened.event());
        CHECK(assigned.assigned_ids.size() == 8);
        CHECK(assigned.assigned_ids.front().id == "rect1");
        CHECK(assigned.assigned_ids.front().element == "rect");
    }
    CHECK(document.depth() == 0);
    check_root_canvas(document);
    const std::optional<Id> layer = named(document, "layer");
    CHECK(layer.has_value());
    if (layer) check_layer(document, *layer);
    check_generated_names(document);
    check_polygon(document);
    check_text(document);
    check_empty_transform();
}

void check_roundtrip() {
    Document document;
    CHECK(open_full(document).ok());
    const std::filesystem::path saved = file_named("svg_io_saved.svg");
    CHECK(save(document, saved.string()).ok());
    const std::string text = read_text(saved);
    CHECK(text.find("href=\"#mark\"") != std::string::npos);
    CHECK(text.find("xlink:href") == std::string::npos);
    CHECK(text.find("opacity=\"0.5\"") != std::string::npos);
    Document reread;
    CHECK(open(reread, saved.string()).ok());
    CHECK(named(reread, "rect1").has_value());
    CHECK(named(reread, "small").has_value());
    CHECK(named(reread, "text1").has_value());
    const std::optional<Id> polygon = named(reread, "polygon1");
    CHECK(polygon.has_value());
    if (polygon) {
        const auto payload = element_at(reread, *polygon);
        CHECK(payload && payload->paint_attr.opacity == 0.5F);
    }
    const std::optional<SVGNode> root = element_at(reread, reread.root());
    CHECK(root.has_value());
    if (root) {
        const Container& container = std::get<Container>(root->data);
        const Container::SVG& canvas =
            std::get<Container::SVG>(container.specific);
        CHECK(canvas.xmlns == "http://www.w3.org/2000/svg");
        CHECK(canvas.view_box.has_value());
        if (canvas.view_box) {
            CHECK(to_text(*canvas.view_box) == "0 0 320 200");
        }
    }
    check_composite_kind();
}

}  // namespace svg_io_test
