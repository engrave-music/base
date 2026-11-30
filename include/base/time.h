#pragma once

#include "base/traits.h"

namespace base {

struct Duration {
    constexpr Duration() noexcept = default;

    constexpr explicit Duration(i64 nanos) noexcept : nanos_(nanos) {}

    [[nodiscard]] static constexpr Duration zero() noexcept { return Duration(0); }

    [[nodiscard]] static constexpr Duration ns(i64 n) noexcept { return Duration(n); }

    [[nodiscard]] static constexpr Duration us(i64 n) noexcept { return Duration(n * 1'000LL); }

    [[nodiscard]] static constexpr Duration ms(i64 n) noexcept { return Duration(n * 1'000'000LL); }

    [[nodiscard]] static constexpr Duration s(i64 n) noexcept { return Duration(n * 1'000'000'000LL); }

    [[nodiscard]] static constexpr Duration from_seconds_f64(double secs) noexcept { return Duration(static_cast<i64>(secs * 1e9)); }

    [[nodiscard]] constexpr i64 as_ns() const noexcept { return nanos_; }

    [[nodiscard]] constexpr i64 as_us() const noexcept { return nanos_ / 1'000LL; }

    [[nodiscard]] constexpr i64 as_ms() const noexcept { return nanos_ / 1'000'000LL; }

    [[nodiscard]] constexpr double as_s_f64() const noexcept { return static_cast<double>(nanos_) * 1e-9; }

    [[nodiscard]] constexpr Duration operator-() const noexcept { return Duration(-nanos_); }

    constexpr Duration &operator+=(Duration rhs) noexcept {
        nanos_ += rhs.nanos_;
        return *this;
    }

    constexpr Duration &operator-=(Duration rhs) noexcept {
        nanos_ -= rhs.nanos_;
        return *this;
    }

    constexpr Duration &operator*=(i64 factor) noexcept {
        nanos_ *= factor;
        return *this;
    }

    constexpr Duration &operator/=(i64 divisor) noexcept {
        nanos_ /= divisor;
        return *this;
    }

    friend constexpr Duration operator+(Duration a, Duration b) noexcept { return Duration(a.nanos_ + b.nanos_); }

    friend constexpr Duration operator-(Duration a, Duration b) noexcept { return Duration(a.nanos_ - b.nanos_); }

    friend constexpr Duration operator*(Duration d, i64 factor) noexcept { return Duration(d.nanos_ * factor); }

    friend constexpr Duration operator*(i64 factor, Duration d) noexcept { return Duration(factor * d.nanos_); }

    friend constexpr Duration operator/(Duration d, i64 divisor) noexcept { return Duration(d.nanos_ / divisor); }

    friend constexpr i64 operator/(Duration a, Duration b) noexcept { return a.nanos_ / b.nanos_; }

    friend constexpr bool operator==(Duration a, Duration b) noexcept = default;
    friend constexpr bool operator!=(Duration a, Duration b) noexcept = default;

    friend constexpr bool operator<(Duration a, Duration b) noexcept { return a.nanos_ < b.nanos_; }

    friend constexpr bool operator<=(Duration a, Duration b) noexcept { return a.nanos_ <= b.nanos_; }

    friend constexpr bool operator>(Duration a, Duration b) noexcept { return a.nanos_ > b.nanos_; }

    friend constexpr bool operator>=(Duration a, Duration b) noexcept { return a.nanos_ >= b.nanos_; }

    i64 nanos_ = 0;
};

struct TimePoint {
    constexpr TimePoint() noexcept = default;

    constexpr explicit TimePoint(i64 nanos) noexcept : nanos_(nanos) {}

    [[nodiscard]] constexpr Duration since_epoch() const noexcept { return Duration(nanos_); }

    constexpr TimePoint &operator+=(Duration d) noexcept {
        nanos_ += d.as_ns();
        return *this;
    }

    constexpr TimePoint &operator-=(Duration d) noexcept {
        nanos_ -= d.as_ns();
        return *this;
    }

    friend constexpr Duration operator-(TimePoint a, TimePoint b) noexcept { return Duration(a.nanos_ - b.nanos_); }

    friend constexpr TimePoint operator+(TimePoint tp, Duration d) noexcept { return TimePoint(tp.nanos_ + d.as_ns()); }

    friend constexpr TimePoint operator+(Duration d, TimePoint tp) noexcept { return TimePoint(d.as_ns() + tp.nanos_); }

    friend constexpr TimePoint operator-(TimePoint tp, Duration d) noexcept { return TimePoint(tp.nanos_ - d.as_ns()); }

    friend constexpr bool operator==(TimePoint a, TimePoint b) noexcept = default;
    friend constexpr bool operator!=(TimePoint a, TimePoint b) noexcept = default;

    friend constexpr bool operator<(TimePoint a, TimePoint b) noexcept { return a.nanos_ < b.nanos_; }

    friend constexpr bool operator<=(TimePoint a, TimePoint b) noexcept { return a.nanos_ <= b.nanos_; }

    friend constexpr bool operator>(TimePoint a, TimePoint b) noexcept { return a.nanos_ > b.nanos_; }

    friend constexpr bool operator>=(TimePoint a, TimePoint b) noexcept { return a.nanos_ >= b.nanos_; }

    i64 nanos_ = 0;
};

struct SteadyClock {
    [[nodiscard]] static TimePoint now() noexcept;
};

struct SystemClock {
    [[nodiscard]] static i64 now_unix_ns() noexcept;
};

} // namespace base
