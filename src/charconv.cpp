#include "base/charconv.h"

#include "charconv_internal.h"

namespace base {

namespace {

constexpr u8 kDigitTable[256] = {
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0,   1,   2,   3,
    4,   5,   6,   7,   8,   9,   255, 255, 255, 255, 255, 255, 255, 10,  11,  12,  13,  14,  15,  16,  17,  18,  19,  20,  21,  22,
    23,  24,  25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  255, 255, 255, 255, 255, 255, 10,  11,  12,  13,  14,  15,  16,
    17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
};

constexpr char kLowerDigits36[] = "0123456789abcdefghijklmnopqrstuvwxyz";

struct IntScanResult {
    u64 mag;
    const char *end;
    bool neg;
    bool overflow;
    bool valid;
};

IntScanResult scan_int_raw(StrView s, int radix, bool allow_minus) noexcept {
    IntScanResult out{};
    if (radix < 2 || radix > 36 || s.empty()) return out;

    const char *p = s.data();
    const char *const last = p + s.size();
    bool neg = false;
    if (allow_minus && *p == '-') {
        neg = true;
        ++p;
        if (p == last) return out;
    }

    const u64 max_mag = allow_minus ? (neg ? (u64{1} << 63) : ((u64{1} << 63) - 1ULL)) : ~u64{0};

    if (radix == 10) {
        if (static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0') >= 10u) return out;
        while (p < last && *p == '0') ++p;

        const u64 limit_div = max_mag / 10ULL;
        const u64 limit_rem = max_mag % 10ULL;
        u64 mag = 0;
        bool overflow = false;

        while (p < last) {
            const u32 d = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (d >= 10u) break;
            if (!overflow) {
                if (mag > limit_div || (mag == limit_div && d > limit_rem)) {
                    overflow = true;
                } else {
                    mag = mag * 10ULL + d;
                }
            }
            ++p;
        }
        return IntScanResult{mag, p, neg, overflow, true};
    }

    const u32 r32 = static_cast<u32>(radix);
    if (kDigitTable[static_cast<u8>(*p)] >= r32) return out;
    while (p < last && *p == '0') ++p;

    const u64 r = static_cast<u64>(r32);
    const u64 limit_div = max_mag / r;
    const u64 limit_rem = max_mag % r;
    u64 mag = 0;
    bool overflow = false;

    while (p < last) {
        const u32 d = kDigitTable[static_cast<u8>(*p)];
        if (d >= r32) break;
        if (!overflow) {
            if (mag > limit_div || (mag == limit_div && d > limit_rem)) {
                overflow = true;
            } else {
                mag = mag * r + d;
            }
        }
        ++p;
    }
    return IntScanResult{mag, p, neg, overflow, true};
}

usize format_uint_radix(char *tmp_end, u64 mag, bool neg, int radix) noexcept {
    char *p = tmp_end;
    if (mag == 0) {
        *--p = '0';
    } else if (radix == 16) {
        u64 v = mag;
        while (v != 0) {
            *--p = kLowerDigits36[v & 15u];
            v >>= 4;
        }
    } else if (radix == 2) {
        u64 v = mag;
        while (v != 0) {
            *--p = static_cast<char>('0' + (v & 1u));
            v >>= 1;
        }
    } else if (radix == 8) {
        u64 v = mag;
        while (v != 0) {
            *--p = static_cast<char>('0' + (v & 7u));
            v >>= 3;
        }
    } else {
        const u64 r = static_cast<u64>(radix);
        u64 v = mag;
        while (v != 0) {
            const u64 q = v / r;
            *--p = kLowerDigits36[v - q * r];
            v = q;
        }
    }
    if (neg) *--p = '-';
    return static_cast<usize>(tmp_end - p);
}

// --- Pure-integer exact decimal-to-binary conversion (Nigel Tao / Eisel-Lemire decimal shift) ---

// 768 significant digits distinguish every IEEE-754 binary64 midpoint (longest is (2^53-1)*2^-1075 = 768 digits);
// 800 retained digits during binary shifts add 32 guard digits so truncation can never cross any midpoint.
constexpr i32 kMaxInputDigits = 768;
constexpr i32 kMaxDecimalDigits = 800;
constexpr i32 kLeftShiftPad = 20;
constexpr i32 kDecimalBufSize = kMaxDecimalDigits + kLeftShiftPad + 4;
constexpr i32 kMaxBinShift = 60;
constexpr i64 kMaxAbsExp = 1'000'000'000'000'000LL; // 10^15: saturates only far beyond any representable magnitude.

struct IeeeFormat {
    i32 mant_bits;     // Total significand bits including implicit bit (53 for f64, 24 for f32).
    i32 exp_bits;      // Exponent field width (11 for f64, 8 for f32).
    i32 exp_bias;      // Exponent bias (1023 for f64, 127 for f32).
    i32 min_exp;       // Minimum normal binary exponent (-1022 for f64, -126 for f32).
    i32 max_exp;       // Maximum normal binary exponent (1023 for f64, 127 for f32).
    i32 infinite_exp;  // Biased exponent for Inf/NaN (2047 for f64, 255 for f32).
    i32 min_dec_point; // decimal_point <= min_dec_point is guaranteed underflow to 0.
    i32 max_dec_point; // decimal_point >= max_dec_point is guaranteed overflow to inf.
};

constexpr IeeeFormat kF64Format{53, 11, 1023, -1022, 1023, 2047, -324, 310};
constexpr IeeeFormat kF32Format{24, 8, 127, -126, 127, 255, -46, 40};

// Represents 0.digits[0]digits[1]...digits[num_digits-1] * 10^decimal_point (digits[0] != 0 when num_digits > 0).
struct Decimal {
    u8 digits[kDecimalBufSize];
    i32 num_digits = 0;
    i32 decimal_point = 0;
    bool truncated = false;
};

void decimal_right_shift(Decimal &d, i32 shift) noexcept {
    detail::debug_assert(shift >= 1 && shift <= kMaxBinShift);
    const u64 divisor = u64{1} << shift;
    const u64 mask = divisor - 1ULL;

    i32 read = 0;
    u64 n = 0;
    while (n < divisor) {
        const u64 digit = (read < d.num_digits) ? static_cast<u64>(d.digits[read]) : 0ULL;
        n = n * 10ULL + digit;
        ++read;
    }
    d.decimal_point -= (read - 1);

    i32 write = 0;
    d.digits[write++] = static_cast<u8>(n >> shift);
    n &= mask;

    while (read < d.num_digits) {
        n = n * 10ULL + static_cast<u64>(d.digits[read++]);
        const u8 q = static_cast<u8>(n >> shift);
        n &= mask;
        if (write < kMaxDecimalDigits) {
            d.digits[write++] = q;
        } else if (q != 0) {
            d.truncated = true;
        }
    }

    while (n != 0) {
        if (write >= kMaxDecimalDigits) {
            d.truncated = true;
            break;
        }
        n *= 10ULL;
        const u8 q = static_cast<u8>(n >> shift);
        n &= mask;
        d.digits[write++] = q;
    }

    while (write > 0 && d.digits[write - 1] == 0) {
        --write;
    }
    d.num_digits = write;
}

void decimal_left_shift(Decimal &d, i32 shift) noexcept {
    detail::debug_assert(shift >= 1 && shift <= kMaxBinShift);
    detail::debug_assert(d.num_digits > 0 && d.num_digits <= kMaxDecimalDigits);

    i32 read = d.num_digits - 1;
    i32 write = read + kLeftShiftPad;
    u64 carry = 0;
    for (; read >= 0; --read, --write) {
        const u64 n = (static_cast<u64>(d.digits[read]) << shift) + carry;
        carry = n / 10ULL;
        d.digits[write] = static_cast<u8>(n - carry * 10ULL);
    }
    while (carry != 0) {
        const u64 q = carry / 10ULL;
        d.digits[write--] = static_cast<u8>(carry - q * 10ULL);
        carry = q;
    }

    const i32 start = write + 1;
    const i32 added = kLeftShiftPad - start;
    i32 new_len = d.num_digits + added;
    while (new_len > 0 && d.digits[start + new_len - 1] == 0) {
        --new_len;
    }
    if (new_len > kMaxDecimalDigits) {
        d.truncated = true;
        new_len = kMaxDecimalDigits;
        while (new_len > 0 && d.digits[start + new_len - 1] == 0) {
            --new_len;
        }
    }
    __builtin_memmove(d.digits, d.digits + start, static_cast<usize>(new_len));
    d.num_digits = new_len;
    d.decimal_point += added;
}

Expected<u64, ParseNumError> decimal_to_ieee_bits(Decimal &d, const IeeeFormat &fmt, bool neg) noexcept {
    const u64 sign_bit = neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    if (d.num_digits == 0) {
        return sign_bit;
    }
    if (d.decimal_point <= fmt.min_dec_point) {
        return Unexpected(ParseNumError::Underflow);
    }
    if (d.decimal_point >= fmt.max_dec_point) {
        return Unexpected(ParseNumError::Overflow);
    }

    // Scale d into [1, 2) by powers of 2, strictly monotonically (right-only if >= 2, left-only if < 1).
    i32 exp2 = 0;
    while (d.decimal_point > 0) {
        if (d.decimal_point == 1 && d.digits[0] == 1) break;
        i32 shift = 1;
        if (d.decimal_point == 1) {
            shift = d.digits[0] >= 8 ? 3 : (d.digits[0] >= 4 ? 2 : 1);
        } else {
            // 217705 / 65536 = 3.3219146 < log2(10), so 2^shift <= 10^(dp - 1) never overshoots below 1.0.
            shift = static_cast<i32>((static_cast<i64>(d.decimal_point - 1) * 217705LL) >> 16);
            if (shift < 1) shift = 1;
            if (shift > kMaxBinShift) shift = kMaxBinShift;
        }
        decimal_right_shift(d, shift);
        exp2 += shift;
    }
    while (d.decimal_point <= 0) {
        i32 shift = 1;
        if (d.decimal_point == 0) {
            shift = d.digits[0] >= 5 ? 1 : (d.digits[0] >= 2 ? 2 : 3);
        } else {
            shift = static_cast<i32>((static_cast<i64>(-d.decimal_point) * 217705LL) >> 16);
            if (shift < 1) shift = 1;
            if (shift > kMaxBinShift) shift = kMaxBinShift;
        }
        decimal_left_shift(d, shift);
        exp2 -= shift;
    }
    detail::debug_assert(d.decimal_point == 1 && d.digits[0] == 1);

    if (exp2 > fmt.max_exp) {
        return Unexpected(ParseNumError::Overflow);
    }

    i32 ieee_exp = 0;
    if (exp2 >= fmt.min_exp) {
        ieee_exp = exp2 + fmt.exp_bias;
        decimal_left_shift(d, fmt.mant_bits - 1);
    } else {
        ieee_exp = 0;
        const i32 sub_shift = exp2 - fmt.min_exp + (fmt.mant_bits - 1);
        if (sub_shift < -1) {
            return Unexpected(ParseNumError::Underflow);
        }
        if (sub_shift == -1) {
            // d is in [1, 2); value is d * 0.5 in [0.5, 1.0). Exact 0.5 rounds to even (0 -> Underflow).
            if (d.num_digits == 1 && d.digits[0] == 1 && !d.truncated) {
                return Unexpected(ParseNumError::Underflow);
            }
            return sign_bit | 1ULL;
        }
        if (sub_shift > 0) {
            decimal_left_shift(d, sub_shift);
        }
    }

    u64 m = 0;
    for (i32 i = 0; i < d.decimal_point; ++i) {
        m = m * 10ULL + (i < d.num_digits ? static_cast<u64>(d.digits[i]) : 0ULL);
    }

    bool round_up = false;
    if (d.decimal_point < d.num_digits) {
        const u8 half_digit = d.digits[d.decimal_point];
        if (half_digit > 5u) {
            round_up = true;
        } else if (half_digit == 5u) {
            if (d.num_digits > d.decimal_point + 1 || d.truncated) {
                round_up = true;
            } else {
                round_up = (m & 1ULL) != 0;
            }
        }
    }
    if (round_up) {
        ++m;
    }

    if (ieee_exp == 0) {
        if (m == (u64{1} << (fmt.mant_bits - 1))) {
            ieee_exp = 1;
            m = 0;
        }
    } else if (m == (u64{1} << fmt.mant_bits)) {
        m >>= 1;
        ++ieee_exp;
        if (ieee_exp >= fmt.infinite_exp) {
            return Unexpected(ParseNumError::Overflow);
        }
    }

    const u64 mant_mask = (u64{1} << (fmt.mant_bits - 1)) - 1ULL;
    return sign_bit | (static_cast<u64>(ieee_exp) << (fmt.mant_bits - 1)) | (m & mant_mask);
}

Expected<u64, ParseNumError> exact_from_mantissa(u64 mantissa, i64 exp10, bool neg, const IeeeFormat &fmt) noexcept {
    if (mantissa == 0) {
        return neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    }
    Decimal d;
    u8 rev[20];
    i32 count = 0;
    u64 v = mantissa;
    while (v != 0) {
        const u64 q = v / 10ULL;
        rev[count++] = static_cast<u8>(v - q * 10ULL);
        v = q;
    }
    for (i32 i = 0; i < count; ++i) {
        d.digits[i] = rev[count - 1 - i];
    }
    i32 n = count;
    while (n > 0 && d.digits[n - 1] == 0) --n;
    d.num_digits = n;
    d.truncated = false;

    const i64 dp64 = static_cast<i64>(count) + exp10;
    if (dp64 <= fmt.min_dec_point) return Unexpected(ParseNumError::Underflow);
    if (dp64 >= fmt.max_dec_point) return Unexpected(ParseNumError::Overflow);
    d.decimal_point = static_cast<i32>(dp64);
    return decimal_to_ieee_bits(d, fmt, neg);
}

Expected<u64, ParseNumError> exact_from_span(const char *first, const char *last, const IeeeFormat &fmt) noexcept {
    if (first >= last) return Unexpected(ParseNumError::Invalid);
    const char *p = first;
    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
    }

    Decimal d;
    i64 int_sig_digits = 0;
    i64 leading_frac_zeros = 0;
    bool has_any_digit = false;

    while (p < last && *p == '0') {
        has_any_digit = true;
        ++p;
    }
    while (p < last) {
        const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
        if (dig >= 10u) break;
        has_any_digit = true;
        ++int_sig_digits;
        if (d.num_digits < kMaxInputDigits) {
            d.digits[d.num_digits++] = static_cast<u8>(dig);
        } else if (dig != 0u) {
            d.truncated = true;
        }
        ++p;
    }

    if (p < last && *p == '.') {
        ++p;
        if (d.num_digits == 0) {
            while (p < last && *p == '0') {
                has_any_digit = true;
                ++leading_frac_zeros;
                ++p;
            }
        }
        while (p < last) {
            const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (dig >= 10u) break;
            has_any_digit = true;
            if (d.num_digits < kMaxInputDigits) {
                d.digits[d.num_digits++] = static_cast<u8>(dig);
            } else if (dig != 0u) {
                d.truncated = true;
            }
            ++p;
        }
    }

    if (!has_any_digit) return Unexpected(ParseNumError::Invalid);

    i64 exp_val = 0;
    if (p < last && (*p == 'e' || *p == 'E')) {
        ++p;
        bool exp_neg = false;
        if (p < last && (*p == '+' || *p == '-')) {
            exp_neg = (*p == '-');
            ++p;
        }
        if (p >= last || static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0') >= 10u) {
            return Unexpected(ParseNumError::Invalid);
        }
        while (p < last) {
            const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (dig >= 10u) break;
            if (exp_val < kMaxAbsExp) {
                exp_val = exp_val * 10LL + static_cast<i64>(dig);
            }
            ++p;
        }
        if (exp_neg) exp_val = -exp_val;
    }

    if (p != last) return Unexpected(ParseNumError::Invalid);

    while (d.num_digits > 0 && d.digits[d.num_digits - 1] == 0) {
        --d.num_digits;
    }
    if (d.num_digits == 0) {
        return neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    }

    const i64 dp64 = (int_sig_digits > 0 ? int_sig_digits : -leading_frac_zeros) + exp_val;
    if (dp64 <= fmt.min_dec_point) return Unexpected(ParseNumError::Underflow);
    if (dp64 >= fmt.max_dec_point) return Unexpected(ParseNumError::Overflow);
    d.decimal_point = static_cast<i32>(dp64);
    return decimal_to_ieee_bits(d, fmt, neg);
}

struct FloatScanResult {
    u64 mantissa;
    i64 exp10;
    const char *end;
    bool neg;
    bool truncated;
    bool valid;
};

FloatScanResult scan_float_prefix(StrView s) noexcept {
    FloatScanResult out{};
    if (s.empty()) return out;

    const char *p = s.data();
    const char *const last = p + s.size();
    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
        if (p == last) return out;
    }

    u64 mantissa = 0;
    i32 sig_digits = 0;
    i64 digit_exp10 = 0;
    bool truncated = false;
    bool has_any_digit = false;

    while (p < last && *p == '0') {
        has_any_digit = true;
        ++p;
    }
    while (p < last) {
        const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
        if (dig >= 10u) break;
        has_any_digit = true;
        if (sig_digits < 19) {
            mantissa = mantissa * 10ULL + dig;
            ++sig_digits;
        } else {
            ++digit_exp10;
            if (dig != 0u) truncated = true;
        }
        ++p;
    }

    if (p < last && *p == '.') {
        ++p;
        if (sig_digits == 0) {
            while (p < last && *p == '0') {
                has_any_digit = true;
                --digit_exp10;
                ++p;
            }
        }
        while (p < last) {
            const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (dig >= 10u) break;
            has_any_digit = true;
            if (sig_digits < 19) {
                mantissa = mantissa * 10ULL + dig;
                ++sig_digits;
                --digit_exp10;
            } else if (dig != 0u) {
                truncated = true;
            }
            ++p;
        }
    }

    if (!has_any_digit) return out;

    const char *valid_end = p;
    i64 raw_exp = 0;
    if (p < last && (*p == 'e' || *p == 'E')) {
        const char *q = p + 1;
        bool exp_neg = false;
        if (q < last && (*q == '+' || *q == '-')) {
            exp_neg = (*q == '-');
            ++q;
        }
        if (q < last && static_cast<u32>(static_cast<u8>(*q)) - static_cast<u32>('0') < 10u) {
            while (q < last) {
                const u32 dig = static_cast<u32>(static_cast<u8>(*q)) - static_cast<u32>('0');
                if (dig >= 10u) break;
                if (raw_exp < kMaxAbsExp) {
                    raw_exp = raw_exp * 10LL + static_cast<i64>(dig);
                }
                ++q;
            }
            if (exp_neg) raw_exp = -raw_exp;
            valid_end = q;
        }
    }

    return FloatScanResult{mantissa, digit_exp10 + raw_exp, valid_end, neg, truncated, true};
}

} // namespace

namespace detail::charconv {

Expected<f64, ParseNumError> parse_f64_exact_decimal(const char *first, const char *last) noexcept {
    auto bits = exact_from_span(first, last, kF64Format);
    if (!bits) return Unexpected(bits.error());
    return __builtin_bit_cast(f64, *bits);
}

Expected<f32, ParseNumError> parse_f32_exact_decimal(const char *first, const char *last) noexcept {
    auto bits = exact_from_span(first, last, kF32Format);
    if (!bits) return Unexpected(bits.error());
    return __builtin_bit_cast(f32, static_cast<u32>(*bits));
}

} // namespace detail::charconv

namespace detail {

Expected<i64, ParseNumError> from_chars_i64(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, true);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    return scan.neg ? static_cast<i64>(0ULL - scan.mag) : static_cast<i64>(scan.mag);
}

Expected<u64, ParseNumError> from_chars_u64(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, false);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    return scan.mag;
}

Expected<Parsed<i64>, ParseNumError> from_chars_i64_prefix(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, true);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    const i64 val = scan.neg ? static_cast<i64>(0ULL - scan.mag) : static_cast<i64>(scan.mag);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    return Parsed<i64>{val, rest};
}

Expected<Parsed<u64>, ParseNumError> from_chars_u64_prefix(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, false);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    return Parsed<u64>{scan.mag, rest};
}

Expected<f64, ParseNumError> from_chars_f64(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.mantissa == 0) return scan.neg ? -0.0 : 0.0;

    if (!scan.truncated) {
        f64 out = 0.0;
        if (charconv::eisel_lemire_f64(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return out;
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF64Format);
        if (!bits) return Unexpected(bits.error());
        return __builtin_bit_cast(f64, *bits);
    }
    return charconv::parse_f64_exact_decimal(s.data(), scan.end);
}

Expected<f32, ParseNumError> from_chars_f32(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.mantissa == 0) return scan.neg ? -0.0f : 0.0f;

    if (!scan.truncated) {
        f32 out = 0.0f;
        if (charconv::eisel_lemire_f32(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return out;
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF32Format);
        if (!bits) return Unexpected(bits.error());
        return __builtin_bit_cast(f32, static_cast<u32>(*bits));
    }
    return charconv::parse_f32_exact_decimal(s.data(), scan.end);
}

Expected<Parsed<f64>, ParseNumError> from_chars_f64_prefix(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    if (scan.mantissa == 0) return Parsed<f64>{scan.neg ? -0.0 : 0.0, rest};

    if (!scan.truncated) {
        f64 out = 0.0;
        if (charconv::eisel_lemire_f64(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return Parsed<f64>{out, rest};
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF64Format);
        if (!bits) return Unexpected(bits.error());
        return Parsed<f64>{__builtin_bit_cast(f64, *bits), rest};
    }
    auto val = charconv::parse_f64_exact_decimal(s.data(), scan.end);
    if (!val) return Unexpected(val.error());
    return Parsed<f64>{*val, rest};
}

Expected<Parsed<f32>, ParseNumError> from_chars_f32_prefix(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    if (scan.mantissa == 0) return Parsed<f32>{scan.neg ? -0.0f : 0.0f, rest};

    if (!scan.truncated) {
        f32 out = 0.0f;
        if (charconv::eisel_lemire_f32(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return Parsed<f32>{out, rest};
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF32Format);
        if (!bits) return Unexpected(bits.error());
        return Parsed<f32>{__builtin_bit_cast(f32, static_cast<u32>(*bits)), rest};
    }
    auto val = charconv::parse_f32_exact_decimal(s.data(), scan.end);
    if (!val) return Unexpected(val.error());
    return Parsed<f32>{*val, rest};
}

Optional<StrView> to_chars_u64(Span<char> buf, u64 value, int radix) noexcept {
    if (radix < 2 || radix > 36) return nullopt;
    if (radix == 10) {
        if (buf.size() >= kMaxIntChars) {
            char *end = charconv::write_u64_to(buf.data(), value);
            return StrView(buf.data(), static_cast<usize>(end - buf.data()));
        }
        char tmp[kMaxIntChars];
        char *end = charconv::write_u64_to(tmp, value);
        const usize len = static_cast<usize>(end - tmp);
        if (len > buf.size()) return nullopt;
        __builtin_memcpy(buf.data(), tmp, len);
        return StrView(buf.data(), len);
    }
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, value, false, radix);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp + kMaxBinChars - len, len);
    return StrView(buf.data(), len);
}

Optional<StrView> to_chars_i64(Span<char> buf, i64 value, int radix) noexcept {
    if (radix < 2 || radix > 36) return nullopt;
    if (radix == 10) {
        if (buf.size() >= kMaxIntChars) {
            char *end = charconv::write_i64_to(buf.data(), value);
            return StrView(buf.data(), static_cast<usize>(end - buf.data()));
        }
        char tmp[kMaxIntChars];
        char *end = charconv::write_i64_to(tmp, value);
        const usize len = static_cast<usize>(end - tmp);
        if (len > buf.size()) return nullopt;
        __builtin_memcpy(buf.data(), tmp, len);
        return StrView(buf.data(), len);
    }
    const bool neg = value < 0;
    const u64 mag = neg ? (0ULL - static_cast<u64>(value)) : static_cast<u64>(value);
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, mag, neg, radix);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp + kMaxBinChars - len, len);
    return StrView(buf.data(), len);
}

Optional<StrView> to_chars_f64(Span<char> buf, f64 value) noexcept {
    const u64 bits = __builtin_bit_cast(u64, value);
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    if (exp_bits == 0x7FFu) [[unlikely]] {
        const bool is_nan = (bits & ((u64{1} << 52) - 1ULL)) != 0;
        const StrView tok = is_nan ? StrView("nan", 3) : ((bits >> 63) != 0 ? StrView("-inf", 4) : StrView("inf", 3));
        if (buf.size() < tok.size()) return nullopt;
        __builtin_memcpy(buf.data(), tok.data(), tok.size());
        return StrView(buf.data(), tok.size());
    }
    if (buf.size() >= kMaxFloatChars) {
        char *end = charconv::write_f64_to(buf.data(), value);
        return StrView(buf.data(), static_cast<usize>(end - buf.data()));
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f64_to(tmp, value);
    const usize len = static_cast<usize>(end - tmp);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp, len);
    return StrView(buf.data(), len);
}

Optional<StrView> to_chars_f32(Span<char> buf, f32 value) noexcept {
    const u32 bits = __builtin_bit_cast(u32, value);
    const u32 exp_bits = (bits >> 23) & 0xFFu;
    if (exp_bits == 0xFFu) [[unlikely]] {
        const bool is_nan = (bits & ((u32{1} << 23) - 1u)) != 0;
        const StrView tok = is_nan ? StrView("nan", 3) : ((bits >> 31) != 0 ? StrView("-inf", 4) : StrView("inf", 3));
        if (buf.size() < tok.size()) return nullopt;
        __builtin_memcpy(buf.data(), tok.data(), tok.size());
        return StrView(buf.data(), tok.size());
    }
    if (buf.size() >= kMaxFloatChars) {
        char *end = charconv::write_f32_to(buf.data(), value);
        return StrView(buf.data(), static_cast<usize>(end - buf.data()));
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f32_to(tmp, value);
    const usize len = static_cast<usize>(end - tmp);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp, len);
    return StrView(buf.data(), len);
}

void append_chars_u64(StrBuf &out, u64 value, int radix) {
    debug_assert(radix >= 2 && radix <= 36);
    if (radix < 2 || radix > 36) return;
    if (radix == 10) {
        char tmp[kMaxIntChars];
        char *end = charconv::write_u64_to(tmp, value);
        out.append(tmp, static_cast<usize>(end - tmp));
        return;
    }
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, value, false, radix);
    out.append(tmp + kMaxBinChars - len, len);
}

void append_chars_i64(StrBuf &out, i64 value, int radix) {
    debug_assert(radix >= 2 && radix <= 36);
    if (radix < 2 || radix > 36) return;
    if (radix == 10) {
        char tmp[kMaxIntChars];
        char *end = charconv::write_i64_to(tmp, value);
        out.append(tmp, static_cast<usize>(end - tmp));
        return;
    }
    const bool neg = value < 0;
    const u64 mag = neg ? (0ULL - static_cast<u64>(value)) : static_cast<u64>(value);
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, mag, neg, radix);
    out.append(tmp + kMaxBinChars - len, len);
}

void append_chars_f64(StrBuf &out, f64 value) {
    const u64 bits = __builtin_bit_cast(u64, value);
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    if (exp_bits == 0x7FFu) [[unlikely]] {
        const bool is_nan = (bits & ((u64{1} << 52) - 1ULL)) != 0;
        out.append(is_nan ? StrView("nan", 3) : ((bits >> 63) != 0 ? StrView("-inf", 4) : StrView("inf", 3)));
        return;
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f64_to(tmp, value);
    out.append(tmp, static_cast<usize>(end - tmp));
}

void append_chars_f32(StrBuf &out, f32 value) {
    const u32 bits = __builtin_bit_cast(u32, value);
    const u32 exp_bits = (bits >> 23) & 0xFFu;
    if (exp_bits == 0xFFu) [[unlikely]] {
        const bool is_nan = (bits & ((u32{1} << 23) - 1u)) != 0;
        out.append(is_nan ? StrView("nan", 3) : ((bits >> 31) != 0 ? StrView("-inf", 4) : StrView("inf", 3)));
        return;
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f32_to(tmp, value);
    out.append(tmp, static_cast<usize>(end - tmp));
}

} // namespace detail

} // namespace base
