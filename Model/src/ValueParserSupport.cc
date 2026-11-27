#include "ValueParserSupport.hh"

#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>

namespace ModelValue::detail {

std::string_view trimmed(std::string_view text) {
    constexpr std::string_view spaces = " \t\r\n";
    const std::size_t first = text.find_first_not_of(spaces);
    if (first == std::string_view::npos) return {};
    text.remove_prefix(first);
    text.remove_suffix(text.size() -
                       (text.find_last_not_of(spaces) + 1));
    return text;
}

std::string ascii_lower(std::string_view text) {
    std::string lowered;
    lowered.reserve(text.size());
    for (const char character : text) {
        lowered.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(character))));
    }
    return lowered;
}

std::optional<float> finite_float(double value) {
    if (!std::isfinite(value)) return std::nullopt;
    const float narrowed = static_cast<float>(value);
    if (!std::isfinite(narrowed)) return std::nullopt;
    return narrowed;
}

std::optional<float> number(std::string_view text) {
    text = trimmed(text);
    if (text.empty()) return std::nullopt;
    double value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
    return finite_float(value);
}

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

int hex_digit(char digit) {
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}

std::optional<uint8_t> hex_byte(char high, char low) {
    const int top = hex_digit(high);
    const int bottom = hex_digit(low);
    if (top < 0 || bottom < 0) return std::nullopt;
    return static_cast<uint8_t>(top * 16 + bottom);
}

std::vector<std::string_view> values_of(std::string_view text) {
    std::vector<std::string_view> values;
    std::size_t index = 0;
    while (index < text.size()) {
        const std::size_t separator = text.find_first_of(" \t\r\n,", index);
        if (separator != index) {
            values.push_back(text.substr(index, separator - index));
        }
        if (separator == std::string_view::npos) break;
        index = text.find_first_not_of(" \t\r\n,", separator);
        if (index == std::string_view::npos) break;
    }
    return values;
}

std::optional<Color> rgb_function(std::string_view text) {
    if (!text.starts_with("rgb(") || !text.ends_with(")")) return std::nullopt;
    text.remove_prefix(4);
    text.remove_suffix(1);
    const std::vector<std::string_view> parts = values_of(text);
    if (parts.size() != 3) return std::nullopt;

    uint8_t channels[3] = {0, 0, 0};
    for (std::size_t index = 0; index < 3; ++index) {
        std::string_view part = trimmed(parts[index]);
        const bool percent = part.ends_with("%");
        if (percent) part.remove_suffix(1);
        const std::optional<float> value = number(part);
        if (!value) return std::nullopt;
        const float channel = percent ? *value * 255.0F / 100.0F : *value;
        if (!std::isfinite(channel) || channel < 0.0F || channel > 255.0F) {
            return std::nullopt;
        }
        channels[index] = static_cast<uint8_t>(channel + 0.5F);
    }
    return Color{Color::FuncRGB{channels[0], channels[1], channels[2]}};
}

}  // namespace ModelValue::detail
