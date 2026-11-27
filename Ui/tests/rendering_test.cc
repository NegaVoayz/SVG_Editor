#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Brief.hh"
#include "Rendering.hh"

namespace {

using namespace svg_editor;

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::printf("FAIL line %d: %s\n", line, expression);
    ++failures;
}

LengthPercentage units(float value) {
    return Length{value, Length::Unit::UserUnit};
}

ir::Entity element(std::string id, std::string type, std::string display_name) {
    return ir::Entity{std::move(id), std::move(type), std::move(display_name), {}, {}, {}};
}

ir::Entity rectangle(std::string id) {
    ir::Entity value = element(std::move(id), "svg:rect", "rect");
    value.properties = {
        {"x", units(1)}, {"y", units(2)}, {"w", units(3)}, {"h", units(4)}};
    return value;
}

}  // namespace

#define CHECK(condition) check((condition), #condition, __LINE__)

void check_tree_views() {
    const ir::Entity svg = [] {
        ir::Entity value = element("", "svg:svg", "svg");
        value.properties = {{"", "(800 x 600 user units)"}};
        return value;
    }();
    const ir::Entity layer = element("layer", "svg:g", "g");
    ir::Entity item = rectangle("r");
    item.properties.push_back({"fill", Paint{Color{Color::Named{Color::NamedColorId::Red}}}});

    const ir::TreeView tree{
        {{0, true, svg, ir::entity_brief(svg)},
         {1, true, layer, ir::entity_brief(layer)},
         {2, true, item, ir::entity_brief(item)}}};
    CHECK(render(tree) ==
          "svg (800 x 600 user units)\n"
          "└── g#layer\n"
          "    └── rect#r x=1 y=2 w=3 h=4 fill=red");

    ir::Entity sibling = rectangle("s");
    const ir::TreeView siblings{
        {{0, true, svg, ir::entity_brief(svg)},
         {1, false, layer, ir::entity_brief(layer)},
         {2, true, item, ir::entity_brief(item)},
         {1, true, sibling, ir::entity_brief(sibling)}}};
    CHECK(render(siblings) ==
          "svg (800 x 600 user units)\n"
          "├── g#layer\n"
          "│   └── rect#r x=1 y=2 w=3 h=4 fill=red\n"
          "└── rect#s x=1 y=2 w=3 h=4");

}

void check_node_views() {
    const ir::Entity svg = [] {
        ir::Entity value = element("", "svg:svg", "svg");
        value.properties = {{"", "(800 x 600 user units)"}};
        return value;
    }();
    const ir::Entity layer = element("layer", "svg:g", "g");
    ir::Entity item = rectangle("r");
    item.properties.push_back(
        {"fill", Paint{Color{Color::Named{Color::NamedColorId::Red}}}});
    CHECK(render(ir::NodeView{svg, std::nullopt}) ==
          "svg (800 x 600 user units)");
    CHECK(render(ir::BriefView{ir::EntityRef::named("r"),
                                "* rect#r x=1 y=2"}) ==
          "* rect#r x=1 y=2");
    CHECK(render(ir::NodeView{item, svg}) ==
          "rect#r  parent=svg\n"
          "  x=1 y=2 w=3 h=4\n"
          "  fill=red");

    ir::Entity featured = element("title", "svg:text", "text");
    featured.properties = {
        {"class", "heading"}, {"", "(20,40)"}, {"font-size", units(12)}};
    featured.text = "My Diagram";
    featured.transform = translated(units(5), units(6));
    CHECK(render(ir::NodeView{featured, layer}) ==
          "text#title  parent=g#layer\n"
          "  class=heading\n"
          "  (20,40) font-size=12\n"
          "  transform=translate(5 6)\n"
          "  text=\"My Diagram\"");

    // A plugin type is rendered from its IR descriptor just like a standard type.
    ir::Entity box = element("status", "svg-editor.box", "box");
    box.properties = {{"x", units(10)}, {"y", units(20)}, {"w", units(120)},
                      {"h", units(40)}, {"label", std::string{"Ready"}}};
    CHECK(render(ir::NodeView{box, svg}) ==
          "box#status  parent=svg\n"
          "  x=10 y=20 w=120 h=40\n"
          "  label=Ready");

}

void check_reports_and_history() {
    const ir::Entity svg = element("", "svg:svg", "svg");
    ir::Entity box = element("status", "svg-editor.box", "box");
    ir::Report report;
    report.kind = ir::ResultKind::Change;
    report.summary = "box#status created";
    CHECK(render(report) == "box#status created");

    report.summary.clear();
    report.operation = "update";
    report.target = box;
    report.parent = svg;
    report.properties = {{"opacity", 0.5}};
    CHECK(render(report) == "box#status in svg: opacity=0.5");

    CHECK(render(ir::Failure{"svg-editor.box", "unsupported", "cannot ungroup box"}) ==
          "error: plugin \"svg-editor.box\": cannot ungroup box");
    CHECK(render(ir::Failure{"", "missing", "no such shape: gone"}) ==
          "error: no such shape: gone");

    ir::HistoryView history;
    history.baseline = 1;
    history.head = 3;
    history.position = 2;
    history.depth = 3;
    history.limit = 1;
    history.entries = {
        {1, 2, "rect#r created"},
        {2, 3, "box#b created"},
        {3, 4, "rect#r moved by (1, 2)"},
    };
    history.head = 4;
    CHECK(render(history) ==
          "4  rect#r moved by (1, 2) (HEAD)\n"
          "3  box#b created\n"
          "2  rect#r created\n"
          "1  baseline");

    report.summary = "checked out 3";
    report.timeline = history;
    CHECK(render(report) ==
          "checked out 3\n"
          "4  rect#r moved by (1, 2) (HEAD)\n"
          "3  box#b created\n"
          "2  rect#r created\n"
          "1  baseline");

    CHECK(render(ir::PropertyView{{"r", "fill"}, std::string{"red"}}) ==
          "r.fill=red");
    const ir::Result result{ir::ResultKind::View,
                            ir::View{ir::PropertyView{
                                {"r", "fill"}, std::string{"red"}}}};
    CHECK(result.ok());
    CHECK(render(result) == "r.fill=red");

    CHECK(render(ir::ChangeView{ir::EntityRef::named("r"), true}) ==
          "r.changed=true");
    CHECK(render(ir::ChangeView{ir::EntityRef::root(), false}) ==
          "svg.changed=false");

}

void check_directory_and_values() {
    CHECK(render(ir::DirectoryView{
              "C:/work",
              {{"docs", ir::DirectoryKind::Directory},
               {"demo.svg", ir::DirectoryKind::File},
               {"broken", ir::DirectoryKind::Other}}}) ==
          "[DIR]  docs\n[FILE]  demo.svg\n[OTHER]  broken");
    CHECK(render(ir::DirectoryView{"C:/empty", {}}) == "(empty directory)");

    ir::Entity values = element("v", "test:values", "values");
    values.properties = {
        {"text", std::string{"a b"}},
        {"boolean", true},
        {"integer", std::int64_t{7}},
        {"number", 1.25},
        {"length", units(2)},
        {"paint", Paint{Color{Color::Named{Color::NamedColorId::Blue}}}},
        {"transform", rotated(30.0F)},
    };
    const std::string rendered =
        render(ir::TreeView{{{0, true, values, ir::entity_brief(values)}}});
    CHECK(rendered.find("text=\"a b\" boolean=true integer=7 number=1.25 length=2 paint=blue") !=
          std::string::npos);
    CHECK(rendered.find("transform=rotate(30)") != std::string::npos);

}

int main() {
    check_tree_views();
    check_node_views();
    check_reports_and_history();
    check_directory_and_values();
    return failures == 0 ? 0 : 1;
}
