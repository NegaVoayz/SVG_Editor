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

void check_layer_fill(const std::optional<SVGNode>& payload) {
    if (!payload || !payload->paint_attr.fill) return;
    const Color& fill = std::get<Color>(*payload->paint_attr.fill);
    CHECK(std::get<Color::Named>(fill.specific).id == Color::NamedColorId::Red);
}

void check_paint_server(const PaintServer* server) {
    CHECK(server != nullptr);
    if (server == nullptr) return;
    CHECK(server->url == "url(#paint)");
    CHECK(server->fallback.has_value());
}

void check_layer_stroke(const std::optional<SVGNode>& payload) {
    if (!payload || !payload->paint_attr.stroke) return;
    check_paint_server(std::get_if<PaintServer>(&*payload->paint_attr.stroke));
}

void check_layer(const Document& document, Id layer) {
    const std::optional<SVGNode> payload = element_at(document, layer);
    CHECK(payload.has_value());
    check_layer_fill(payload);
    check_layer_stroke(payload);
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

const Shape::Polygon* polygon_of(const SVGNode& payload) {
    const Shape* shape = std::get_if<Shape>(&payload.data);
    return shape == nullptr ? nullptr
                            : std::get_if<Shape::Polygon>(&shape->specific);
}

void check_polygon_points(const Shape::Polygon* points) {
    CHECK(points != nullptr);
    if (points == nullptr) return;
    CHECK(points->points.size() == 3);
    if (points->points.size() != 3) return;
    CHECK(std::get<Length>(points->points[2].x).value == 5.0F);
    CHECK(std::get<Length>(points->points[2].y).value == 10.0F);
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
    check_polygon_points(polygon_of(*payload));
}

void check_identity_transform(const std::optional<Id>& node,
                              const Document& document) {
    CHECK(node.has_value());
    if (node) CHECK(is_identity(document.transform(*node)));
}

void check_empty_transform() {
    const auto path = file_named("svg_io_empty_transform.svg");
    CHECK(write_text(
        path,
        R"(<svg><g id="plain" transform=""/><g id="spaced" transform="   "/></svg>)"));
    Document document;
    CHECK(open(document, path.string()).ok());
    check_identity_transform(named(document, "plain"), document);
    check_identity_transform(named(document, "spaced"), document);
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

std::string plain_text_of(const std::optional<Node>& payload) {
    if (!payload || !std::holds_alternative<PlainText>(*payload)) return {};
    return std::get<PlainText>(*payload).content;
}

std::string text_content(const Document& document, Id node) {
    std::string content;
    for (const Id child : document.children(node)) {
        content += plain_text_of(document.node(child));
    }
    return content;
}

void check_text_style(const std::optional<SVGNode>& payload) {
    if (!payload || !std::holds_alternative<Text>(payload->data)) return;
    const Text& value = std::get<Text>(payload->data);
    CHECK(value.common.text_anchor == Text::Anchor::Middle);
    CHECK(to_text(*present_length_percentage(value.common.font_size)) == "12pt");
}

void check_text(const Document& document) {
    const std::optional<Id> text = named(document, "text1");
    CHECK(text.has_value());
    if (!text) return;
    CHECK(text_content(document, *text) == "Hello & <SVG>");
    check_text_style(element_at(document, *text));
}

}  // namespace

const event::Opened* opened_event(const Outcome& opened) {
    if (!opened.ok()) return nullptr;
    return std::get_if<event::Opened>(&opened.event());
}

void check_assigned_ids(const Outcome& opened) {
    const event::Opened* assigned = opened_event(opened);
    CHECK(assigned != nullptr);
    if (assigned == nullptr) return;
    CHECK(assigned->assigned_ids.size() == 8);
    CHECK(assigned->assigned_ids.front().id == "rect1");
    CHECK(assigned->assigned_ids.front().element == "rect");
}

void check_layer_exists(const Document& document) {
    const std::optional<Id> layer = named(document, "layer");
    CHECK(layer.has_value());
    if (layer) check_layer(document, *layer);
}

void check_full_document() {
    Document document;
    const Outcome opened = open_full(document);
    CHECK(opened.ok());
    check_assigned_ids(opened);
    CHECK(document.depth() == 0);
    check_root_canvas(document);
    check_layer_exists(document);
    check_generated_names(document);
    check_polygon(document);
    check_text(document);
    check_empty_transform();
}

void check_reread_polygon(const Document& document) {
    const std::optional<Id> polygon = named(document, "polygon1");
    CHECK(polygon.has_value());
    if (!polygon) return;
    const std::optional<SVGNode> payload = element_at(document, *polygon);
    CHECK(payload.has_value());
    if (!payload) return;
    CHECK(payload->paint_attr.opacity == 0.5F);
}

void check_reread_canvas(const Document& document) {
    const std::optional<SVGNode> root = element_at(document, document.root());
    CHECK(root.has_value());
    if (!root) return;
    const Container& container = std::get<Container>(root->data);
    const Container::SVG& canvas = std::get<Container::SVG>(container.specific);
    CHECK(canvas.xmlns == "http://www.w3.org/2000/svg");
    CHECK(canvas.view_box.has_value());
    if (canvas.view_box) CHECK(to_text(*canvas.view_box) == "0 0 320 200");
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
    check_reread_polygon(reread);
    check_reread_canvas(reread);
    check_composite_kind();
}

}  // namespace svg_io_test
