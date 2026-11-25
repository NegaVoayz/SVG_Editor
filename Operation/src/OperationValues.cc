#include "OperationValues.hh"

#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <system_error>

namespace svg_editor::operation {

namespace {

std::optional<Length::Unit> unit_of(std::string_view text) {
    if (text.empty()) return Length::Unit::UserUnit;
    if (text == "em") return Length::Unit::Em;
    if (text == "ex") return Length::Unit::Ex;
    if (text == "px") return Length::Unit::Px;
    if (text == "pt") return Length::Unit::Pt;
    if (text == "mm") return Length::Unit::Mm;
    if (text == "cm") return Length::Unit::Cm;
    if (text == "in") return Length::Unit::In;
    return std::nullopt;
}

std::optional<float> finite_float(double value) {
    if (!std::isfinite(value)) return std::nullopt;
    const float narrowed = static_cast<float>(value);
    if (!std::isfinite(narrowed)) return std::nullopt;
    return narrowed;
}

std::optional<float> number_of(std::string_view text) {
    if (text.empty()) return std::nullopt;
    double value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
    return finite_float(value);
}

int hex_digit(char digit) {
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}

std::optional<std::uint8_t> hex_byte(char high, char low) {
    const int top = hex_digit(high);
    const int bottom = hex_digit(low);
    if (top < 0 || bottom < 0) return std::nullopt;
    return static_cast<std::uint8_t>(top * 16 + bottom);
}

std::string lowercase(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const char character : text) {
        result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
    }
    return result;
}

std::optional<Color> rgb_function(std::string_view text) {
    if (!text.starts_with("rgb(") || !text.ends_with(")")) return std::nullopt;
    text.remove_prefix(4);
    text.remove_suffix(1);
    std::uint8_t channel[3] = {0, 0, 0};
    for (int index = 0; index < 3; ++index) {
        const std::size_t comma = text.find(',');
        const bool last = index == 2;
        if (last ? comma != std::string_view::npos : comma == std::string_view::npos) {
            return std::nullopt;
        }
        std::string_view part = text.substr(0, comma);
        if (!last) text.remove_prefix(comma + 1);
        while (!part.empty() && part.front() == ' ') part.remove_prefix(1);
        while (!part.empty() && part.back() == ' ') part.remove_suffix(1);
        const bool percent = part.ends_with("%");
        if (percent) part.remove_suffix(1);
        const std::optional<float> value = number_of(part);
        if (!value) return std::nullopt;
        const float amount = percent ? *value * 255.0F / 100.0F : *value;
        if (!std::isfinite(amount) || amount < 0.0F || amount > 255.0F) {
            return std::nullopt;
        }
        channel[index] = static_cast<std::uint8_t>(amount + 0.5F);
    }
    return Color{Color::FuncRGB{channel[0], channel[1], channel[2]}};
}

}  // namespace

std::optional<LengthPercentage> parse_length(std::string_view text) {
    if (text.empty()) return std::nullopt;
    double value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr == begin) return std::nullopt;
    const std::optional<float> narrowed = finite_float(value);
    if (!narrowed) return std::nullopt;
    const std::string_view unit{parsed.ptr, static_cast<std::size_t>(end - parsed.ptr)};
    if (unit == "%") return Percentage{*narrowed};
    const std::optional<Length::Unit> named = unit_of(unit);
    if (!named) return std::nullopt;
    return Length{*narrowed, *named};
}

std::optional<Color> parse_color(std::string_view text) {
    const std::string lowered = lowercase(text);
    if (lowered == "none") return Color{Color::None{}};
    if (lowered == "currentcolor") return Color{Color::Current{}};
    if (const std::optional<Color::NamedColorId> named = named_color_of(text)) {
        return Color{Color::Named{*named}};
    }
    if (const std::optional<Color::SystemColorId> system = system_color_of(text)) {
        return Color{Color::System{*system}};
    }
    if (text.starts_with("rgb(")) return rgb_function(text);
    if (!text.starts_with("#")) return std::nullopt;
    const std::string_view digits = text.substr(1);
    if (digits.size() == 3) {
        const std::optional<std::uint8_t> r = hex_byte(digits[0], digits[0]);
        const std::optional<std::uint8_t> g = hex_byte(digits[1], digits[1]);
        const std::optional<std::uint8_t> b = hex_byte(digits[2], digits[2]);
        if (!r || !g || !b) return std::nullopt;
        return Color{Color::RGB{*r, *g, *b}};
    }
    if (digits.size() == 6) {
        const std::optional<std::uint8_t> r = hex_byte(digits[0], digits[1]);
        const std::optional<std::uint8_t> g = hex_byte(digits[2], digits[3]);
        const std::optional<std::uint8_t> b = hex_byte(digits[4], digits[5]);
        if (!r || !g || !b) return std::nullopt;
        return Color{Color::RGB{*r, *g, *b}};
    }
    return std::nullopt;
}

std::optional<float> parse_number(std::string_view text) { return number_of(text); }

}  // namespace svg_editor::operation
