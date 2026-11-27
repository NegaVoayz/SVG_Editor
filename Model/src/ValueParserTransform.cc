#include "ValueParser.hh"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "ValueParserSupport.hh"

namespace ModelValue {

namespace {

using TransformWords = std::vector<std::string_view>;
using TransformParser = std::optional<Transform> (*)(const TransformWords&);

bool arity(std::size_t count, std::size_t first, std::size_t second) {
    return count == first || count == second;
}

std::optional<LengthPercentage> translation_y(const TransformWords& words) {
    if (words.size() == 1) {
        return LengthPercentage{Length{0.0F, Length::Unit::UserUnit}};
    }
    return parse_length(words[1]);
}

std::optional<Transform> translate_step(const TransformWords& words) {
    if (!arity(words.size(), 1, 2)) return std::nullopt;
    return parse_length(words[0]).and_then([&](const LengthPercentage& x) {
        return translation_y(words).transform([&](const LengthPercentage& y) {
            return translated(x, y);
        });
    });
}

std::optional<float> scale_factor_y(const TransformWords& words, float x) {
    if (words.size() == 1) return x;
    return parse_number(words[1]);
}

std::optional<Transform> scale_step(const TransformWords& words) {
    if (!arity(words.size(), 1, 2)) return std::nullopt;
    return parse_number(words[0]).and_then([&](float x) {
        return scale_factor_y(words, x).transform(
            [&](float y) { return scaled(x, y); });
    });
}

std::optional<Transform> rotation_about_point(const TransformWords& words,
                                              float degrees) {
    return parse_length(words[1]).and_then([&](const LengthPercentage& x) {
        return parse_length(words[2]).and_then(
            [&](const LengthPercentage& y) {
                return rotation_about(degrees, x, y);
            });
    });
}

std::optional<Transform> rotate_step(const TransformWords& words) {
    if (!arity(words.size(), 1, 3)) return std::nullopt;
    return parse_number(words[0]).and_then([&](float degrees) {
        return words.size() == 1
                   ? std::optional<Transform>{rotated(degrees)}
                   : rotation_about_point(words, degrees);
    });
}

std::optional<Transform> skew_x_step(const TransformWords& words) {
    if (words.size() != 1) return std::nullopt;
    const std::optional<float> degrees = parse_number(words[0]);
    if (!degrees) return std::nullopt;
    return skewed_x(*degrees);
}

std::optional<Transform> skew_y_step(const TransformWords& words) {
    if (words.size() != 1) return std::nullopt;
    const std::optional<float> degrees = parse_number(words[0]);
    if (!degrees) return std::nullopt;
    return skewed_y(*degrees);
}

std::optional<std::array<float, 6>> six_numbers(const TransformWords& words) {
    return parse_number(words[0]).and_then([&](float a) {
        return parse_number(words[1]).and_then([&](float b) {
            return parse_number(words[2]).and_then([&](float c) {
                return parse_number(words[3]).and_then([&](float d) {
                    return parse_number(words[4]).and_then([&](float e) {
                        return parse_number(words[5]).transform([&](float f) {
                            return std::array<float, 6>{a, b, c, d, e, f};
                        });
                    });
                });
            });
        });
    });
}

std::optional<Transform> matrix_step(const TransformWords& words) {
    if (words.size() != 6) return std::nullopt;
    return six_numbers(words).transform([](const std::array<float, 6>& value) {
        return matrix_transform(value[0], value[1], value[2], value[3],
                                value[4], value[5]);
    });
}

const detail::StringMap<TransformParser>& transform_steps() {
    static const detail::StringMap<TransformParser> values{
        {"translate", &translate_step},
        {"scale", &scale_step},
        {"rotate", &rotate_step},
        {"skewX", &skew_x_step},
        {"skewY", &skew_y_step},
        {"matrix", &matrix_step},
    };
    return values;
}

std::optional<Transform> parse_step(std::string_view name,
                                    const TransformWords& words) {
    const auto found = transform_steps().find(name);
    return found == transform_steps().end() ? std::nullopt
                                            : found->second(words);
}

struct CallBounds {
    std::size_t open;
    std::size_t close;
};

std::optional<CallBounds> call_bounds(std::string_view text) {
    const std::size_t open = text.find('(');
    if (open == std::string_view::npos) return std::nullopt;
    const std::size_t close = text.find(')', open + 1);
    if (close == std::string_view::npos) return std::nullopt;
    return CallBounds{open, close};
}

using TransformCall = std::pair<std::string_view, std::string_view>;

std::optional<TransformCall> transform_call(std::string_view& text) {
    const std::optional<CallBounds> bounds = call_bounds(text);
    if (!bounds) return std::nullopt;
    const std::string_view name = detail::trimmed(text.substr(0, bounds->open));
    const std::string_view body =
        text.substr(bounds->open + 1, bounds->close - bounds->open - 1);
    text.remove_prefix(bounds->close + 1);
    return TransformCall{name, body};
}

std::optional<Transform> compose_call(const Transform& result,
                                      std::string_view& text) {
    return transform_call(text).and_then(
        [&](const TransformCall& call) {
            return parse_step(call.first, detail::values_of(call.second))
                .and_then([&](const Transform& step) {
                    return compose(result, step);
                });
        });
}

// The comma between two calls is syntax, not part of the next call's name.
std::string_view next_piece(std::string_view text) {
    text = detail::trimmed(text);
    if (text.starts_with(",")) text.remove_prefix(1);
    return detail::trimmed(text);
}

bool empty_or_none(std::string_view text) {
    return text.empty() || text == "none";
}

std::optional<Transform> parse_calls(std::string_view text) {
    Transform result;
    while (!text.empty()) {
        const std::optional<Transform> composed = compose_call(result, text);
        if (!composed) return std::nullopt;
        result = *composed;
        text = next_piece(text);
    }
    return result;
}

}  // namespace

std::optional<Transform> parse_transform(std::string_view text) {
    text = detail::trimmed(text);
    if (empty_or_none(text)) return Transform{};
    return parse_calls(text);
}

}  // namespace ModelValue
