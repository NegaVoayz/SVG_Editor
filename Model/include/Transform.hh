#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "BasicType.hh"
#include "Color.hh"
#include "Units.hh"

inline constexpr Id no_id = std::numeric_limits<Id>::max();

struct Transform {
    float a = 1.0F;
    float b = 0.0F;
    float c = 0.0F;
    float d = 1.0F;
    LengthPercentage e = Length{0.0F, Length::Unit::UserUnit};
    LengthPercentage f = Length{0.0F, Length::Unit::UserUnit};
};

inline constexpr double transform_pi = 3.141592653589793238462643383279502884;

inline double radians_of(double degrees) { return degrees * (transform_pi / 180.0); }
inline double degrees_of(double radians_value) { return radians_value * (180.0 / transform_pi); }

inline bool transform_length_is_zero(const LengthPercentage& value) {
    return numeric_value(value) == 0.0F;
}

inline bool all_finite(const std::array<float, 4>& values) {
    return std::ranges::all_of(values, [](float value) {
        return std::isfinite(value);
    });
}

inline bool is_finite(const Transform& transform) {
    const std::array<float, 4> linear{transform.a, transform.b, transform.c,
                                      transform.d};
    return all_finite(linear) && is_finite(transform.e) &&
           is_finite(transform.f);
}

inline bool identity_linear(const Transform& transform) {
    const std::array<float, 4> linear{transform.a, transform.b, transform.c,
                                      transform.d};
    return std::ranges::equal(linear, std::array<float, 4>{1.0F, 0.0F, 0.0F, 1.0F});
}

inline bool is_identity(const Transform& transform) {
    return identity_linear(transform) &&
           transform_length_is_zero(transform.e) &&
           transform_length_is_zero(transform.f);
}

inline Transform translated(LengthPercentage x, LengthPercentage y) {
    Transform transform;
    transform.e = std::move(x);
    transform.f = std::move(y);
    return transform;
}

inline Transform scaled(double x, double y) {
    Transform transform;
    transform.a = static_cast<float>(x);
    transform.d = static_cast<float>(y);
    return transform;
}

inline Transform rotated(double degrees_value) {
    Transform transform;
    const double angle = radians_of(degrees_value);
    const double cosine = std::cos(angle);
    const double sine = std::sin(angle);
    transform.a = static_cast<float>(cosine);
    transform.b = static_cast<float>(sine);
    transform.c = static_cast<float>(-sine);
    transform.d = static_cast<float>(cosine);
    return transform;
}

inline Transform skewed_x(double degrees_value) {
    Transform transform;
    transform.c = static_cast<float>(std::tan(radians_of(degrees_value)));
    return transform;
}

inline Transform skewed_y(double degrees_value) {
    Transform transform;
    transform.b = static_cast<float>(std::tan(radians_of(degrees_value)));
    return transform;
}

inline Transform matrix_transform(double a, double b, double c, double d,
                                  double e, double f) {
    Transform transform;
    transform.a = static_cast<float>(a);
    transform.b = static_cast<float>(b);
    transform.c = static_cast<float>(c);
    transform.d = static_cast<float>(d);
    transform.e = Length{static_cast<float>(e), Length::Unit::UserUnit};
    transform.f = Length{static_cast<float>(f), Length::Unit::UserUnit};
    return transform;
}

// One axis of a composed translation: scale the inner offset by the matching outer
// column, add the other column's contribution, then add the outer offset.
inline std::optional<LengthPercentage> composed_translation(
    const LengthPercentage& inner_first, const LengthPercentage& inner_second,
    double first_scale, double second_scale,
    const LengthPercentage& outer_value) {
    return Geometry::sum(Geometry::scaled(inner_first, first_scale),
                         Geometry::scaled(inner_second, second_scale))
        .and_then([&](const LengthPercentage& summed) {
            return Geometry::sum(summed, outer_value);
        });
}

inline std::optional<Transform> with_translation(Transform result,
                                                 const LengthPercentage& x,
                                                 const LengthPercentage& y) {
    result.e = x;
    result.f = y;
    return is_finite(result) ? std::optional<Transform>{std::move(result)}
                             : std::nullopt;
}

inline std::optional<Transform> compose(const Transform& outer,
                                        const Transform& inner) {
    Transform result;
    const double oa = outer.a;
    const double ob = outer.b;
    const double oc = outer.c;
    const double od = outer.d;
    const double ia = inner.a;
    const double ib = inner.b;
    const double ic = inner.c;
    const double id = inner.d;
    result.a = static_cast<float>(oa * ia + oc * ib);
    result.b = static_cast<float>(ob * ia + od * ib);
    result.c = static_cast<float>(oa * ic + oc * id);
    result.d = static_cast<float>(ob * ic + od * id);

    return composed_translation(inner.e, inner.f, oa, oc, outer.e).and_then(
        [&](const LengthPercentage& x) {
            return composed_translation(inner.e, inner.f, ob, od, outer.f)
                .and_then([&](const LengthPercentage& y) {
                    return with_translation(result, x, y);
                });
        });
}

inline std::optional<Transform> rotation_about(
    float degrees_value, LengthPercentage x, LengthPercentage y) {
    const std::optional<Transform> centered = compose(
        rotated(degrees_value),
        translated(Geometry::scaled(x, -1.0), Geometry::scaled(y, -1.0)));
    if (!centered) return std::nullopt;
    return compose(translated(x, y), *centered);
}

enum class SkewAxis { X, Y };

struct TransformParts {
    LengthPercentage x, y;
    float rotation = 0.0F;
    float scale_x = 1.0F;
    float scale_y = 1.0F;
    float skew = 0.0F;
    SkewAxis skew_axis = SkewAxis::X;
};

// A matrix that is a rotation times a non-uniform scale can be decomposed either by
// letting the x column own the rotation or the y column. Both are exact; the skew entry
// depends on that choice, so it is the expression that differs.
inline double decomposed_x_skew(double a, double b, double c, double d,
                                double cosine, double sine, double scale_y) {
    return std::fabs(a) >= std::fabs(b)
               ? (c + sine * scale_y) / a
               : (d - cosine * scale_y) / b;
}

inline TransformParts decomposed_with_x(const Transform& transform) {
    TransformParts parts;
    parts.x = transform.e;
    parts.y = transform.f;
    parts.skew_axis = SkewAxis::X;

    const double a = transform.a;
    const double b = transform.b;
    const double c = transform.c;
    const double d = transform.d;
    const double scale_x = std::hypot(a, b);
    parts.scale_x = static_cast<float>(scale_x);
    if (scale_x > 0.0) {
        const double cosine = a / scale_x;
        const double sine = b / scale_x;
        const double determinant = a * d - b * c;
        parts.scale_y = static_cast<float>(determinant / scale_x);
        parts.rotation = static_cast<float>(degrees_of(std::atan2(b, a)));
        const double skew = decomposed_x_skew(
            a, b, c, d, cosine, sine, static_cast<double>(parts.scale_y));
        parts.skew = static_cast<float>(degrees_of(std::atan(skew)));
        return parts;
    }
    parts.scale_y = static_cast<float>(std::hypot(c, d));
    parts.rotation =
        parts.scale_y > 0.0F
            ? static_cast<float>(degrees_of(std::atan2(-c, d)))
            : 0.0F;
    return parts;
}

inline TransformParts decomposed_with_y(const Transform& transform) {
    TransformParts parts;
    parts.x = transform.e;
    parts.y = transform.f;
    parts.skew_axis = SkewAxis::Y;

    const double a = transform.a;
    const double b = transform.b;
    const double c = transform.c;
    const double d = transform.d;
    const double scale_y = std::hypot(c, d);
    parts.scale_y = static_cast<float>(scale_y);
    if (scale_y > 0.0) {
        const double cosine = d / scale_y;
        const double sine = -c / scale_y;
        parts.rotation = static_cast<float>(degrees_of(std::atan2(-c, d)));
        parts.scale_x = static_cast<float>(a * cosine + b * sine);
        const double skew = (b * cosine - a * sine) / scale_y;
        parts.skew = static_cast<float>(degrees_of(std::atan(skew)));
        return parts;
    }
    parts.scale_x = static_cast<float>(std::hypot(a, b));
    parts.rotation =
        parts.scale_x > 0.0F
            ? static_cast<float>(degrees_of(std::atan2(b, a)))
            : 0.0F;
    return parts;
}

inline constexpr double transform_suppression_ulps = 8.0;
inline constexpr double transform_degrees_per_radian = 57.295779513082320876;

inline double transform_linear_tolerance(double scale_x, double scale_y) {
    return transform_suppression_ulps * std::numeric_limits<float>::epsilon() *
           std::max(std::fabs(scale_x), std::fabs(scale_y));
}

inline double transform_translation_tolerance(const LengthPercentage& x,
                                              const LengthPercentage& y) {
    return transform_suppression_ulps * std::numeric_limits<float>::epsilon() *
           std::max(std::fabs(static_cast<double>(numeric_value(x))),
                    std::fabs(static_cast<double>(numeric_value(y))));
}

inline double transform_angle_tolerance(double scale_x, double scale_y) {
    const double scale = std::max(std::fabs(scale_x), std::fabs(scale_y));
    if (scale == 0.0) return 0.0;
    return transform_suppression_ulps * std::numeric_limits<float>::epsilon() *
           transform_degrees_per_radian / scale;
}

inline std::string number_text_of(float value, bool exact) {
    return exact ? exact_number_text(value) : number_text(value);
}

inline bool magnitude_within(const LengthPercentage& value, double tolerance) {
    return std::fabs(static_cast<double>(numeric_value(value))) <= tolerance;
}

inline bool angle_within(float degrees_value, double tolerance) {
    return std::fabs(static_cast<double>(degrees_value)) <= tolerance;
}

inline std::string axis_text(const LengthPercentage& value, bool zero,
                             bool exact) {
    return zero ? std::string{"0"}
                : (exact ? svg_text(value) : to_text(value));
}

inline std::string translate_text_step(const TransformParts& parts, bool exact,
                                       double tolerance) {
    const bool x_zero = magnitude_within(parts.x, tolerance);
    const bool y_zero = magnitude_within(parts.y, tolerance);
    if (x_zero && y_zero) return {};
    return "translate(" + axis_text(parts.x, x_zero, exact) + " " +
           axis_text(parts.y, y_zero, exact) + ")";
}

inline std::string rotate_text_step(const TransformParts& parts, bool exact,
                                    double tolerance) {
    return angle_within(parts.rotation, tolerance)
               ? std::string{}
               : "rotate(" + number_text_of(parts.rotation, exact) + ")";
}

inline bool linear_scaled(float scale, double tolerance) {
    return std::fabs(static_cast<double>(scale) - 1.0) > tolerance;
}

inline std::string scale_text_step(const TransformParts& parts, bool exact,
                                   double tolerance) {
    const bool x_scaled = linear_scaled(parts.scale_x, tolerance);
    const bool y_scaled = linear_scaled(parts.scale_y, tolerance);
    if (!x_scaled && !y_scaled) return {};
    return "scale(" + number_text_of(parts.scale_x, exact) + " " +
           number_text_of(parts.scale_y, exact) + ")";
}

inline std::string skew_text_step(const TransformParts& parts, bool exact,
                                  double tolerance) {
    if (angle_within(parts.skew, tolerance)) return {};
    const char* name = parts.skew_axis == SkewAxis::Y ? "skewY(" : "skewX(";
    return name + number_text_of(parts.skew, exact) + ")";
}

inline void append_step(std::string& text, std::string_view step) {
    if (!text.empty()) text += ' ';
    text += step;
}

template<std::size_t Count>
inline std::string joined_steps(const std::array<std::string, Count>& steps) {
    std::string text;
    for (const std::string& step : steps) {
        if (!step.empty()) append_step(text, step);
    }
    return text;
}

inline std::string transform_parts_text(const TransformParts& parts,
                                        bool exact = false) {
    const double linear_tolerance =
        transform_linear_tolerance(parts.scale_x, parts.scale_y);
    const double translation_tolerance =
        transform_translation_tolerance(parts.x, parts.y);
    const double angle_tolerance =
        transform_angle_tolerance(parts.scale_x, parts.scale_y);
    return joined_steps(std::array<std::string, 4>{
        translate_text_step(parts, exact, translation_tolerance),
        rotate_text_step(parts, exact, angle_tolerance),
        scale_text_step(parts, exact, linear_tolerance),
        skew_text_step(parts, exact, angle_tolerance),
    });
}

// Between the two exact decompositions the shorter text wins; an equal length is broken
// by the smaller skew, which keeps the round trip stable.
inline bool y_decomposition_preferred(const TransformParts& x,
                                      const TransformParts& y) {
    const std::size_t x_size = transform_parts_text(x).size();
    const std::size_t y_size = transform_parts_text(y).size();
    if (x_size != y_size) return y_size < x_size;
    return std::fabs(y.skew) < std::fabs(x.skew);
}

inline TransformParts decomposed(const Transform& transform) {
    const TransformParts x = decomposed_with_x(transform);
    const TransformParts y = decomposed_with_y(transform);
    return y_decomposition_preferred(x, y) ? y : x;
}

inline std::string transform_text(const Transform& transform) {
    return transform_parts_text(decomposed(transform));
}

inline std::string to_text(const Transform& transform) {
    return transform_text(transform);
}

inline std::string svg_text(const Transform& transform) {
    return transform_parts_text(decomposed(transform), true);
}
