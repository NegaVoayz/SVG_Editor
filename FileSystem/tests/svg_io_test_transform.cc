#include "svg_io_test_shared.hh"

namespace svg_io_test {

void check_transform_serialization() {
    const auto trs = file_named("svg_io_transform_trs.svg");
    CHECK(write_text(
        trs,
        R"SVG(<svg><rect id="turned" width="10" height="10" transform="matrix(0 1 -1 0 10 0)"/></svg>)SVG"));
    Document trs_document;
    CHECK(open(trs_document, trs.string()).ok());
    CHECK(save(trs_document, trs.string()).ok());
    CHECK(read_text(trs).find("transform=\"translate(10 0) rotate(90)\"") !=
          std::string::npos);

    const auto skew = file_named("svg_io_transform_skew.svg");
    CHECK(write_text(
        skew,
        R"SVG(<svg><rect id="sheared" width="10" height="10" transform="skewY(15)"/></svg>)SVG"));
    Document skew_document;
    CHECK(open(skew_document, skew.string()).ok());
    CHECK(save(skew_document, skew.string()).ok());
    CHECK(read_text(skew).find("transform=\"skewY(15)\"") !=
          std::string::npos);

    const auto micro = file_named("svg_io_micro_transform.svg");
    CHECK(write_text(
        micro,
        R"SVG(<svg><rect id="moved" width="1" height="1" transform="translate(0.000001 0)"/><rect id="turned" width="1" height="1" transform="rotate(0.0005)"/></svg>)SVG"));
    Document micro_document;
    CHECK(open(micro_document, micro.string()).ok());
    CHECK(save(micro_document, micro.string()).ok());
    const std::string micro_text = read_text(micro);
    CHECK(micro_text.find("transform=\"translate(1e-06 0)\"") !=
          std::string::npos);
    CHECK(micro_text.find("transform=\"rotate(") != std::string::npos);

    const auto tiny = file_named("svg_io_tiny_number.svg");
    CHECK(write_text(
        tiny,
        R"(<svg><rect id="tiny" x="0.0000004" y="-0" width="1" height="1" stroke-width="0.00000045"/></svg>)"));
    Document tiny_document;
    CHECK(open(tiny_document, tiny.string()).ok());
    CHECK(save(tiny_document, tiny.string()).ok());
    const std::string text = read_text(tiny);
    CHECK(text.find("x=\"" + exact_number_text(4.0e-7F) + "\"") !=
          std::string::npos);
    CHECK(text.find("y=\"0\"") != std::string::npos);
    CHECK(text.find("stroke-width=\"" + exact_number_text(4.5e-7F) + "\"") !=
          std::string::npos);
    Document reread;
    CHECK(open(reread, tiny.string()).ok());
    const std::optional<Id> node = named(reread, "tiny");
    CHECK(node.has_value());
    if (node) {
        const auto payload = element_at(reread, *node);
        const auto* shape =
            payload ? std::get_if<Shape>(&payload->data) : nullptr;
        const auto* rect =
            shape == nullptr ? nullptr
                             : std::get_if<Shape::Rect>(&shape->specific);
        CHECK(rect != nullptr);
        if (rect != nullptr) {
            CHECK(std::get<Length>(rect->x).value == 4.0e-7F);
            CHECK(std::get<Length>(rect->y).value == 0.0F);
        }
    }
}

}  // namespace svg_io_test
