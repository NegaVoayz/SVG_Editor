#include "ValueParserSupport.hh"

#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace ModelValue::detail {

namespace {

const StringMap<Length::Unit>& unit_names() {
    static const StringMap<Length::Unit> values{
        {"em", Length::Unit::Em}, {"ex", Length::Unit::Ex},
        {"px", Length::Unit::Px}, {"pt", Length::Unit::Pt},
        {"mm", Length::Unit::Mm}, {"cm", Length::Unit::Cm},
        {"in", Length::Unit::In},
    };
    return values;
}

std::optional<double> parse_double(std::string_view text) {
    double value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{}) return std::nullopt;
    if (parsed.ptr != end) return std::nullopt;
    return value;
}

constexpr std::size_t byte_index(char character) {
    return static_cast<unsigned char>(character);
}

constexpr void fill_digit_run(std::array<signed char, 256>& table,
                              std::size_t first, std::size_t count,
                              int start_value) {
    for (std::size_t index = 0; index < count; ++index) {
        table[first + index] =
            static_cast<signed char>(start_value + static_cast<int>(index));
    }
}

constexpr std::array<signed char, 256> hex_table() {
    std::array<signed char, 256> table{};
    table.fill(-1);
    fill_digit_run(table, '0', 10, 0);
    fill_digit_run(table, 'a', 6, 10);
    fill_digit_run(table, 'A', 6, 10);
    return table;
}

std::size_t skip_separators(std::string_view text, std::size_t index) {
    return text.find_first_not_of(" \t\r\n,", index);
}

bool rgb_spelling(std::string_view text) {
    return text.starts_with("rgb(") && text.ends_with(")");
}

std::optional<float> scaled_percent(std::string_view part) {
    part.remove_suffix(1);
    const std::optional<float> value = number(part);
    if (!value) return std::nullopt;
    return *value * 255.0F / 100.0F;
}

std::optional<float> channel_value(std::string_view part) {
    return part.ends_with("%") ? scaled_percent(part) : number(part);
}

constexpr bool within(float value, float low, float high) {
    return low <= value && value <= high;
}

bool channel_in_range(float channel) {
    return std::isfinite(channel) && within(channel, 0.0F, 255.0F);
}

std::optional<uint8_t> rgb_channel(std::string_view part) {
    const std::optional<float> channel = channel_value(trimmed(part));
    if (!channel || !channel_in_range(*channel)) return std::nullopt;
    return static_cast<uint8_t>(*channel + 0.5F);
}

std::optional<std::array<uint8_t, 3>> rgb_channels(
    const std::vector<std::string_view>& parts) {
    if (parts.size() != 3) return std::nullopt;
    return std::optional<uint8_t>{rgb_channel(parts[0])}.and_then(
        [&](uint8_t red) {
            return rgb_channel(parts[1]).and_then([&](uint8_t green) {
                return rgb_channel(parts[2]).transform([&](uint8_t blue) {
                    return std::array<uint8_t, 3>{red, green, blue};
                });
            });
        });
}

}  // namespace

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
    const std::optional<double> value = parse_double(text);
    if (!value) return std::nullopt;
    return finite_float(*value);
}

std::optional<Length::Unit> unit_of(std::string_view text) {
    if (text.empty()) return Length::Unit::UserUnit;
    const StringMap<Length::Unit>& units = unit_names();
    const auto found = units.find(text);
    return found == units.end() ? std::nullopt
                                : std::optional<Length::Unit>{found->second};
}

int hex_digit(char digit) {
    static constexpr std::array<signed char, 256> table = hex_table();
    return table[byte_index(digit)];
}

std::optional<uint8_t> hex_byte(char high, char low) {
    const int top = hex_digit(high);
    const int bottom = hex_digit(low);
    if (top < 0 || bottom < 0) return std::nullopt;
    return static_cast<uint8_t>(top * 16 + bottom);
}

std::vector<std::string_view> values_of(std::string_view text) {
    std::vector<std::string_view> values;
    std::size_t index = skip_separators(text, 0);
    while (index != std::string_view::npos) {
        const std::size_t end = text.find_first_of(" \t\r\n,", index);
        const std::size_t length =
            end == std::string_view::npos ? text.size() - index : end - index;
        values.push_back(text.substr(index, length));
        index = skip_separators(text, index + length);
    }
    return values;
}

std::optional<Color> rgb_function(std::string_view text) {
    if (!rgb_spelling(text)) return std::nullopt;
    const std::optional<std::array<uint8_t, 3>> channels =
        rgb_channels(values_of(text.substr(4, text.size() - 5)));
    if (!channels) return std::nullopt;
    return Color{Color::FuncRGB{(*channels)[0], (*channels)[1], (*channels)[2]}};
}

}  // namespace ModelValue::detail
