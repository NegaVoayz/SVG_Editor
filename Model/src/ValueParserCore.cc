#include "ValueParser.hh"

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ValueParserSupport.hh"

namespace ModelValue {

namespace {

struct NumberPrefix {
    float value;
    std::string_view rest;
};

bool consumed_number(const std::from_chars_result& parsed, const char* begin) {
    return parsed.ec == std::errc{} && parsed.ptr != begin;
}

std::optional<NumberPrefix> number_prefix(std::string_view text) {
    double value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (!consumed_number(parsed, begin)) return std::nullopt;
    const std::optional<float> narrowed = detail::finite_float(value);
    if (!narrowed) return std::nullopt;
    return NumberPrefix{
        *narrowed,
        std::string_view{parsed.ptr,
                         static_cast<std::size_t>(end - parsed.ptr)}};
}

std::optional<LengthPercentage> unit_length(float value, std::string_view unit) {
    return detail::unit_of(unit).transform([value](Length::Unit named) {
        return LengthPercentage{Length{value, named}};
    });
}

std::optional<LengthPercentage> length_after_number(float value,
                                                    std::string_view unit) {
    if (unit == "%") return Percentage{value};
    return unit_length(value, unit);
}

std::optional<Color> keyword_color(std::string_view text) {
    const std::string lowered = detail::ascii_lower(text);
    if (lowered == "none") return Color{Color::None{}};
    if (lowered == "currentcolor") return Color{Color::Current{}};
    return std::nullopt;
}

std::optional<Color> named_or_system_color(std::string_view text) {
    return named_color_of(text)
        .transform([](Color::NamedColorId named) {
            return Color{Color::Named{named}};
        })
        .or_else([text]() -> std::optional<Color> {
            return system_color_of(text).transform(
                [](Color::SystemColorId system) {
                    return Color{Color::System{system}};
                });
        });
}

bool hex_length(std::size_t size) { return size == 3 || size == 6; }

std::size_t hex_step(std::size_t size) { return size == 3 ? 1 : 2; }

bool all_present(const std::optional<uint8_t>& red,
                 const std::optional<uint8_t>& green,
                 const std::optional<uint8_t>& blue) {
    return red.has_value() && green.has_value() && blue.has_value();
}

std::optional<Color> hex_triplet(std::string_view digits, std::size_t step) {
    const std::optional<uint8_t> red =
        detail::hex_byte(digits[0], digits[step - 1]);
    const std::optional<uint8_t> green =
        detail::hex_byte(digits[step], digits[step * 2 - 1]);
    const std::optional<uint8_t> blue =
        detail::hex_byte(digits[step * 2], digits[step * 3 - 1]);
    if (!all_present(red, green, blue)) return std::nullopt;
    return Color{Color::RGB{*red, *green, *blue}};
}

std::optional<Color> hex_color(std::string_view digits) {
    if (!hex_length(digits.size())) return std::nullopt;
    return hex_triplet(digits, hex_step(digits.size()));
}

std::optional<Color> numeric_color(std::string_view text) {
    if (text.starts_with("rgb(")) return detail::rgb_function(text);
    if (!text.starts_with("#")) return std::nullopt;
    return hex_color(text.substr(1));
}

std::optional<Paint> paint_color(std::string_view text) {
    return parse_color(text).transform(
        [](const Color& color) { return Paint{color}; });
}

bool paint_reference_target(std::string_view target) {
    return target.size() >= 2 && target.front() == '#';
}

std::optional<PaintServer> fill_fallback(PaintServer server,
                                         std::string_view fallback) {
    if (fallback.empty()) return server;
    const std::optional<Color> parsed = parse_color(fallback);
    if (!parsed) return std::nullopt;
    server.fallback = *parsed;
    return server;
}

std::optional<Paint> paint_server(std::string_view text, std::size_t close) {
    const std::string_view target = detail::trimmed(text.substr(4, close - 4));
    if (!paint_reference_target(target)) return std::nullopt;
    PaintServer url;
    url.url = std::string{text.substr(0, close + 1)};
    const std::string_view fallback = detail::trimmed(text.substr(close + 1));
    return fill_fallback(std::move(url), fallback)
        .transform([](PaintServer server) { return Paint{std::move(server)}; });
}

std::optional<std::array<float, 4>> four_numbers(
    const std::vector<std::string_view>& values) {
    if (values.size() != 4) return std::nullopt;
    return detail::number(values[0]).and_then([&](float a) {
        return detail::number(values[1]).and_then([&](float b) {
            return detail::number(values[2]).and_then([&](float c) {
                return detail::number(values[3]).transform([&](float d) {
                    return std::array<float, 4>{a, b, c, d};
                });
            });
        });
    });
}

bool nonnegative_size(const std::array<float, 4>& numbers) {
    return numbers[2] >= 0.0F && numbers[3] >= 0.0F;
}

const detail::StringMap<Text::Anchor>& anchor_names() {
    static const detail::StringMap<Text::Anchor> values{
        {"start", Text::Anchor::Start},
        {"middle", Text::Anchor::Middle},
        {"end", Text::Anchor::End},
    };
    return values;
}

bool point_count_ok(std::size_t size) { return size >= 6 && size % 2 == 0; }

std::optional<Shape::Point> point_of(std::string_view x_text,
                                     std::string_view y_text) {
    return parse_length(x_text).and_then([y_text](const LengthPercentage& x) {
        return parse_length(y_text).transform([&x](const LengthPercentage& y) {
            return Shape::Point{x, y};
        });
    });
}

std::optional<std::vector<Shape::Point>> points_of(
    const std::vector<std::string_view>& values) {
    std::vector<Shape::Point> points;
    points.reserve(values.size() / 2);
    for (std::size_t index = 0; index < values.size(); index += 2) {
        std::optional<Shape::Point> point =
            point_of(values[index], values[index + 1]);
        if (!point) return std::nullopt;
        points.push_back(std::move(*point));
    }
    return points;
}

constexpr bool opacity_in_range(float value) {
    return 0.0F <= value && value <= 1.0F;
}

}  // namespace

std::optional<LengthPercentage> parse_length(std::string_view text) {
    text = detail::trimmed(text);
    if (text.empty()) return std::nullopt;
    const std::optional<NumberPrefix> prefix = number_prefix(text);
    if (!prefix) return std::nullopt;
    return length_after_number(prefix->value, prefix->rest);
}

std::optional<float> parse_number(std::string_view text) {
    return detail::number(text);
}

std::optional<Color> parse_color(std::string_view text) {
    const std::string_view value = detail::trimmed(text);
    const std::optional<Color> keyword = keyword_color(value);
    if (keyword) return keyword;
    const std::optional<Color> named = named_or_system_color(value);
    if (named) return named;
    return numeric_color(value);
}

std::optional<Paint> parse_paint(std::string_view text) {
    const std::string_view value = detail::trimmed(text);
    if (!value.starts_with("url(")) return paint_color(value);
    const std::size_t close = value.find(')');
    if (close == std::string_view::npos) return std::nullopt;
    return paint_server(value, close);
}

std::optional<Container::ViewBox> parse_view_box(std::string_view text) {
    const std::optional<std::array<float, 4>> numbers =
        four_numbers(detail::values_of(text));
    if (!numbers) return std::nullopt;
    if (!nonnegative_size(*numbers)) return std::nullopt;
    return Container::ViewBox{
        (*numbers)[0], (*numbers)[1], (*numbers)[2], (*numbers)[3]};
}

std::optional<Text::Anchor> parse_text_anchor(std::string_view text) {
    const std::string lowered = detail::ascii_lower(detail::trimmed(text));
    const detail::StringMap<Text::Anchor>& names = anchor_names();
    const auto found = names.find(lowered);
    return found == names.end()
               ? std::nullopt
               : std::optional<Text::Anchor>{found->second};
}

std::optional<std::vector<Shape::Point>> parse_points(std::string_view text) {
    const std::vector<std::string_view> values = detail::values_of(text);
    if (!point_count_ok(values.size())) return std::nullopt;
    return points_of(values);
}

std::optional<float> parse_opacity(std::string_view text) {
    const std::optional<float> value = detail::number(text);
    if (!value || !opacity_in_range(*value)) return std::nullopt;
    return value;
}

}  // namespace ModelValue
