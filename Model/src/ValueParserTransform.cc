#include "ValueParser.hh"

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ValueParserSupport.hh"

namespace ModelValue {

namespace {

struct StringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept {
        return std::hash<std::string_view>{}(value);
    }
};

template<typename T>
using StringMap =
    std::unordered_map<std::string_view, T, StringHash, std::equal_to<>>;

using TransformWords = std::vector<std::string_view>;
using TransformParser = std::optional<Transform> (*)(const TransformWords&);

std::optional<Transform> translate_step(const TransformWords& words) {
    if (words.size() != 1 && words.size() != 2) return std::nullopt;
    const std::optional<LengthPercentage> x = parse_length(words[0]);
    if (!x) return std::nullopt;
    if (words.size() == 1) {
        return translated(*x, Length{0.0F, Length::Unit::UserUnit});
    }
    const std::optional<LengthPercentage> y = parse_length(words[1]);
    if (!y) return std::nullopt;
    return translated(*x, *y);
}

std::optional<Transform> scale_step(const TransformWords& words) {
    if (words.size() != 1 && words.size() != 2) return std::nullopt;
    const std::optional<float> x = parse_number(words[0]);
    if (!x) return std::nullopt;
    const std::optional<float> y =
        words.size() == 1 ? x : parse_number(words[1]);
    if (!y) return std::nullopt;
    return scaled(*x, *y);
}

std::optional<Transform> rotate_step(const TransformWords& words) {
    if (words.size() != 1 && words.size() != 3) return std::nullopt;
    const std::optional<float> degrees = parse_number(words[0]);
    if (!degrees) return std::nullopt;
    if (words.size() == 1) return rotated(*degrees);
    const std::optional<LengthPercentage> x = parse_length(words[1]);
    const std::optional<LengthPercentage> y = parse_length(words[2]);
    if (!x || !y) return std::nullopt;
    return rotation_about(*degrees, *x, *y);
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

std::optional<Transform> matrix_step(const TransformWords& words) {
    if (words.size() != 6) return std::nullopt;
    float value[6] = {};
    for (std::size_t at = 0; at < 6; ++at) {
        const std::optional<float> number = parse_number(words[at]);
        if (!number) return std::nullopt;
        value[at] = *number;
    }
    return matrix_transform(
        value[0], value[1], value[2], value[3], value[4], value[5]);
}

const StringMap<TransformParser>& transform_steps() {
    static const StringMap<TransformParser> values{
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

std::optional<std::pair<std::string_view, std::string_view>>
transform_call(std::string_view& text) {
    text = detail::trimmed(text);
    if (text.empty()) return std::nullopt;
    const std::size_t open = text.find('(');
    if (open == std::string_view::npos) return std::nullopt;
    const std::size_t close = text.find(')', open + 1);
    if (close == std::string_view::npos) return std::nullopt;
    const std::string_view name = detail::trimmed(text.substr(0, open));
    const std::string_view body =
        text.substr(open + 1, close - open - 1);
    text.remove_prefix(close + 1);
    return std::pair{name, body};
}

}  // namespace

std::optional<Transform> parse_transform(std::string_view text) {
    text = detail::trimmed(text);
    if (text.empty() || text == "none") return Transform{};

    Transform result;
    while (!text.empty()) {
        const auto call = transform_call(text);
        if (!call) return std::nullopt;
        const std::optional<Transform> step =
            parse_step(call->first, detail::values_of(call->second));
        if (!step) return std::nullopt;
        const std::optional<Transform> composed = compose(result, *step);
        if (!composed) return std::nullopt;
        result = *composed;
        text = detail::trimmed(text);
        if (text.starts_with(",")) text.remove_prefix(1);
    }
    return result;
}

}  // namespace ModelValue
