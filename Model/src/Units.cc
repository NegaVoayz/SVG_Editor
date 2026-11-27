#include "Units.hh"

#include <array>
#include <optional>
#include <variant>

namespace Geometry {

namespace {

enum class System { Metric, Imperial };

std::optional<System> system_of(Length::Unit unit) {
    static constexpr std::array<std::optional<System>, 8> systems{
        std::nullopt, std::nullopt, std::nullopt, System::Imperial,
        System::Imperial, System::Metric, System::Metric, System::Imperial};
    const auto index = static_cast<std::size_t>(unit);
    return index < systems.size() ? systems[index] : std::nullopt;
}

// How many of one unit there are in the unit its system is anchored at: a cm for the
// metric system, an inch for the other.
std::optional<double> per_anchor(Length::Unit unit) {
    static constexpr std::array<std::optional<double>, 8> anchors{
        std::nullopt, std::nullopt, std::nullopt, 96.0,
        72.0, 10.0, 1.0, 1.0};
    const auto index = static_cast<std::size_t>(unit);
    return index < anchors.size() ? anchors[index] : std::nullopt;
}

std::optional<double> compatible_factor(Length::Unit from, Length::Unit to) {
    const std::optional<System> from_system = system_of(from);
    const std::optional<System> to_system = system_of(to);
    if (!from_system) return std::nullopt;
    if (from_system != to_system) return std::nullopt;
    return *per_anchor(to) / *per_anchor(from);
}

// The factor that turns a value in one unit into the same length in another. It is only
// ever asked about two units of one system, so both have an anchor.
std::optional<double> factor_between(Length::Unit from, Length::Unit to) {
    if (from == to) return 1.0;
    return compatible_factor(from, to);
}

// Zero is exactly zero in every unit, so it neither needs a conversion nor blocks one: a
// coordinate of 0 can take an offset in any unit, and a zero offset leaves any coordinate
// alone.
bool is_zero(LengthPercentage value) {
    if (std::holds_alternative<Percentage>(value)) return std::get<Percentage>(value).value == 0.0F;
    return std::get<Length>(value).value == 0.0F;
}

std::optional<LengthPercentage> sum_percentages(Percentage left,
                                                LengthPercentage right) {
    const Percentage* value = std::get_if<Percentage>(&right);
    if (value == nullptr) return std::nullopt;
    return Percentage{static_cast<float>(static_cast<double>(left.value) +
                                         static_cast<double>(value->value))};
}

std::optional<LengthPercentage> add_lengths(const Length& left,
                                            const Length& right) {
    if (left.unit == right.unit) {
        return Length{static_cast<float>(static_cast<double>(left.value) +
                                         static_cast<double>(right.value)),
                      left.unit};
    }
    const std::optional<double> factor = factor_between(right.unit, left.unit);
    if (!factor) return std::nullopt;
    return Length{static_cast<float>(static_cast<double>(left.value) +
                                     static_cast<double>(right.value) * *factor),
                  left.unit};
}

std::optional<LengthPercentage> sum_nonzero(LengthPercentage left,
                                            LengthPercentage right) {
    if (const auto* percentage = std::get_if<Percentage>(&left)) {
        return sum_percentages(*percentage, right);
    }
    const Length& a = std::get<Length>(left);
    const Length* b = std::get_if<Length>(&right);
    if (b == nullptr) return std::nullopt;
    return add_lengths(a, *b);
}

}  // namespace

std::optional<LengthPercentage> sum(LengthPercentage left, LengthPercentage right) {
    if (is_zero(right)) return left;
    if (is_zero(left)) return right;
    return sum_nonzero(left, right);
}

LengthPercentage scaled(LengthPercentage value, double factor) {
    if (std::holds_alternative<Percentage>(value)) {
        return Percentage{static_cast<float>(static_cast<double>(std::get<Percentage>(value).value) * factor)};
    }
    const Length& length = std::get<Length>(value);
    return Length{static_cast<float>(static_cast<double>(length.value) * factor), length.unit};
}

}  // namespace Geometry
