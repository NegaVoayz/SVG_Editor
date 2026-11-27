#include "ValueParser.hh"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <utility>

#include "ValueParserSupport.hh"

namespace ModelValue {

std::optional<LengthPercentage> parse_length(std::string_view text) {
    text = detail::trimmed(text);
    if (text.empty()) return std::nullopt;
    double value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr == begin) return std::nullopt;
    const std::optional<float> narrowed = detail::finite_float(value);
    if (!narrowed) return std::nullopt;

    const std::string_view unit{
        parsed.ptr, static_cast<std::size_t>(end - parsed.ptr)};
    if (unit == "%") return Percentage{*narrowed};
    const std::optional<Length::Unit> named = detail::unit_of(unit);
    if (!named) return std::nullopt;
    return Length{*narrowed, *named};
}

std::optional<float> parse_number(std::string_view text) {
    return detail::number(text);
}

std::optional<Color> parse_color(std::string_view text) {
    text = detail::trimmed(text);
    const std::string lowered = detail::ascii_lower(text);
    if (lowered == "none") return Color{Color::None{}};
    if (lowered == "currentcolor") return Color{Color::Current{}};
    if (const auto named = named_color_of(text)) {
        return Color{Color::Named{*named}};
    }
    if (const auto system = system_color_of(text)) {
        return Color{Color::System{*system}};
    }
    if (text.starts_with("rgb(")) return detail::rgb_function(text);
    if (!text.starts_with("#")) return std::nullopt;

    const std::string_view digits = text.substr(1);
    if (digits.size() != 3 && digits.size() != 6) return std::nullopt;
    const std::size_t step = digits.size() == 3 ? 1 : 2;
    const std::optional<uint8_t> r =
        detail::hex_byte(digits[0], digits[step - 1]);
    const std::optional<uint8_t> g =
        detail::hex_byte(digits[step], digits[step * 2 - 1]);
    const std::optional<uint8_t> b =
        detail::hex_byte(digits[step * 2], digits[step * 3 - 1]);
    if (!r || !g || !b) return std::nullopt;
    return Color{Color::RGB{*r, *g, *b}};
}

std::optional<Paint> parse_paint(std::string_view text) {
    text = detail::trimmed(text);
    if (!text.starts_with("url(")) {
        const std::optional<Color> parsed = parse_color(text);
        return parsed ? std::optional<Paint>{Paint{*parsed}} : std::nullopt;
    }

    const std::size_t close = text.find(')');
    if (close == std::string_view::npos) return std::nullopt;
    const std::string_view target =
        detail::trimmed(text.substr(4, close - 4));
    if (target.size() < 2 || target.front() != '#') return std::nullopt;

    PaintServer server;
    server.url = std::string{text.substr(0, close + 1)};
    const std::string_view fallback = detail::trimmed(text.substr(close + 1));
    if (!fallback.empty()) {
        const std::optional<Color> parsed = parse_color(fallback);
        if (!parsed) return std::nullopt;
        server.fallback = *parsed;
    }
    return Paint{std::move(server)};
}

std::optional<Container::ViewBox> parse_view_box(std::string_view text) {
    const std::vector<std::string_view> values = detail::values_of(text);
    if (values.size() != 4) return std::nullopt;
    std::optional<float> numbers[4];
    for (std::size_t index = 0; index < 4; ++index) {
        numbers[index] = detail::number(values[index]);
        if (!numbers[index]) return std::nullopt;
    }
    if (*numbers[2] < 0.0F || *numbers[3] < 0.0F) return std::nullopt;
    return Container::ViewBox{
        *numbers[0], *numbers[1], *numbers[2], *numbers[3]};
}

std::optional<Text::Anchor> parse_text_anchor(std::string_view text) {
    const std::string lowered =
        detail::ascii_lower(detail::trimmed(text));
    if (lowered == "start") return Text::Anchor::Start;
    if (lowered == "middle") return Text::Anchor::Middle;
    if (lowered == "end") return Text::Anchor::End;
    return std::nullopt;
}

std::optional<std::vector<Shape::Point>> parse_points(std::string_view text) {
    const std::vector<std::string_view> values = detail::values_of(text);
    if (values.size() < 6 || values.size() % 2 != 0) return std::nullopt;
    std::vector<Shape::Point> points;
    points.reserve(values.size() / 2);
    for (std::size_t index = 0; index < values.size(); index += 2) {
        const std::optional<LengthPercentage> x = parse_length(values[index]);
        const std::optional<LengthPercentage> y = parse_length(values[index + 1]);
        if (!x || !y) return std::nullopt;
        points.push_back(Shape::Point{*x, *y});
    }
    return points;
}

std::optional<float> parse_opacity(std::string_view text) {
    const std::optional<float> value = detail::number(text);
    if (!value || *value < 0.0F || *value > 1.0F) return std::nullopt;
    return value;
}

}  // namespace ModelValue
