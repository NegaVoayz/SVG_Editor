#include "svg_io_test_shared.hh"

namespace svg_io_test {

namespace {

void check_rejected_files(Document& document) {
    const std::size_t preserved = child_ids(document, document.root()).size();
    const std::vector<std::string> rejected{
        R"(<svg><path/></svg>)",
        R"(<svg viewBox="0 0 -10 10"/>)",
        R"(<svg><rect style="fill:red"/></svg>)",
        R"(<svg><polygon points="0,0 10"/></svg>)",
        R"(<svg><polygon points="0,0 10,0"/></svg>)",
        R"(<svg><rect width="1" height="1" opacity="1.5"/></svg>)",
        R"(<svg><rect width="wide" height="2"/></svg>)",
        R"(<svg><g>words</g></svg>)",
        R"(<svg><g id="same"/><rect id="same"/></svg>)",
        R"(<svg><g id="a b"/></svg>)",
        R"(<svg><rect id="1bad"/></svg>)",
        R"(<not-svg/>)",
    };
    for (std::size_t index = 0; index < rejected.size(); ++index) {
        const auto path =
            file_named("svg_io_rejected_" + std::to_string(index) + ".svg");
        CHECK(write_text(path, rejected[index]));
        const Outcome status = open(document, path.string());
        CHECK(!status.ok());
        CHECK(diagnostic_of(status).has_value());
        CHECK(child_ids(document, document.root()).size() == preserved);
    }
}

}  // namespace

void check_validation() {
    Document document;
    document.reset(Unset{}, Unset{});
    Transaction edit = document.transaction();
    edit.append_child(document.root(), Node{[] {
        SVGNode element;
        element.identity_attr.id = "kept";
        element.data = Container{ChildAttr{}, Container::Group{}};
        return element;
    }()});
    edit.commit();
    check_rejected_files(document);
    CHECK(named(document, "kept").has_value());
    const auto malformed = file_named("svg_io_malformed.svg");
    CHECK(write_text(malformed, "<svg>"));
    CHECK(has_problem(open(document, malformed.string()),
                      SvgProblem::MalformedXml));
}

namespace {

void check_collision_name_assignment() {
    const auto collision_path = file_named("svg_io_collision.svg");
    CHECK(write_text(collision_path,
                     R"(<svg><rect width="1" height="1"/><rect id="rect1" width="2" height="2"/><rect width="3" height="3"/></svg>)"));
    Document collision;
    const Outcome status = open(collision, collision_path.string());
    CHECK(status.ok());
    if (std::holds_alternative<event::Opened>(status.event())) {
        const auto& assigned =
            std::get<event::Opened>(status.event()).assigned_ids;
        CHECK(assigned.size() == 2);
        if (assigned.size() == 2) {
            CHECK(assigned[0].id == "rect2");
            CHECK(assigned[1].id == "rect3");
        }
    }
    CHECK(collision.find("rect2").has_value());
    CHECK(collision.find("rect3").has_value());
}

void check_reserved_name_assignment() {
    const auto reserved_path = file_named("svg_io_reserved.svg");
    CHECK(write_text(
        reserved_path,
        R"(<svg><rect id="svg" width="1" height="1"/><rect id="rect1" width="2" height="2"/><g id="svg"><circle r="1"/></g></svg>)"));
    Document reserved;
    const Outcome reserved_status = open(reserved, reserved_path.string());
    CHECK(reserved_status.ok());
    if (std::holds_alternative<event::Opened>(reserved_status.event())) {
        const auto& assigned =
            std::get<event::Opened>(reserved_status.event()).assigned_ids;
        CHECK(assigned.size() == 3);
        if (assigned.size() == 3) {
            CHECK(assigned[0].id == "rect2");
            CHECK(assigned[0].original_id == "svg");
            CHECK(assigned[1].id == "g1");
            CHECK(assigned[1].original_id == "svg");
            CHECK(assigned[2].id == "circle1");
        }
    }
    CHECK(!reserved.find("svg").has_value());
    CHECK(reserved.find("rect2").has_value());
    CHECK(reserved.find("g1").has_value());
}

}  // namespace

void check_name_assignment() {
    check_collision_name_assignment();
    check_reserved_name_assignment();
}

}  // namespace svg_io_test
