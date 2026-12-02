#include "base/fmt.h"

#include <charconv>
#include <system_error>

#include "charconv_internal.h"

namespace base {

namespace {

void emit_aligned(StrBuf &out, StrView prefix, StrView body, const FormatSpec &spec, bool default_right, bool allow_zero_pad) {
    const usize content_len = prefix.size() + body.size();
    const usize width = static_cast<usize>(spec.width);
    if (width <= content_len) {
        out.append(prefix);
        out.append(body);
        return;
    }

    const usize pad = width - content_len;
    if (spec.align != '\0') {
        if (spec.align == '<') {
            out.append(prefix);
            out.append(body);
            out.append(pad, spec.fill);
        } else if (spec.align == '>') {
            out.append(pad, spec.fill);
            out.append(prefix);
            out.append(body);
        } else { // '^'
            const usize left_pad = pad / 2;
            const usize right_pad = pad - left_pad;
            out.append(left_pad, spec.fill);
            out.append(prefix);
            out.append(body);
            out.append(right_pad, spec.fill);
        }
        return;
    }

    if (spec.zero_pad && allow_zero_pad) {
        out.append(prefix);
        out.append(pad, '0');
        out.append(body);
        return;
    }

    if (default_right) {
        out.append(pad, spec.fill);
        out.append(prefix);
        out.append(body);
    } else {
        out.append(prefix);
        out.append(body);
        out.append(pad, spec.fill);
    }
}

void format_uint_impl(StrBuf &out, u64 mag, bool neg, const FormatSpec &spec) {
    if (spec.type == 'c') {
        const char ch = static_cast<char>(mag);
        emit_aligned(out, StrView(), StrView(&ch, 1), spec, false, false);
        return;
    }

    u32 radix = 10;
    bool upper = false;
    switch (spec.type) {
        case 'b': radix = 2; break;
        case 'B':
            radix = 2;
            upper = true;
            break;
        case 'o': radix = 8; break;
        case 'x': radix = 16; break;
        case 'X':
            radix = 16;
            upper = true;
            break;
        default: radix = 10; break;
    }

    char prefix_buf[4];
    usize prefix_len = 0;
    if (neg) {
        prefix_buf[prefix_len++] = '-';
    } else if (spec.sign == '+') {
        prefix_buf[prefix_len++] = '+';
    } else if (spec.sign == ' ') {
        prefix_buf[prefix_len++] = ' ';
    }

    if (spec.alt) {
        if (radix == 16) {
            prefix_buf[prefix_len++] = '0';
            prefix_buf[prefix_len++] = upper ? 'X' : 'x';
        } else if (radix == 2) {
            prefix_buf[prefix_len++] = '0';
            prefix_buf[prefix_len++] = upper ? 'B' : 'b';
        } else if (radix == 8 && mag != 0) {
            prefix_buf[prefix_len++] = '0';
        }
    }

    const char *digits_table = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char digits_buf[64];
    usize digit_pos = sizeof(digits_buf);
    if (mag == 0) {
        digits_buf[--digit_pos] = '0';
    } else {
        u64 v = mag;
        while (v != 0) {
            digits_buf[--digit_pos] = digits_table[v % radix];
            v /= radix;
        }
    }

    emit_aligned(out, StrView(prefix_buf, prefix_len), StrView(digits_buf + digit_pos, sizeof(digits_buf) - digit_pos), spec, true, true);
}

void format_i64(StrBuf &out, i64 val, const FormatSpec &spec) {
    const bool neg = val < 0;
    // Unsigned negation avoids signed overflow UB for INT64_MIN.
    const u64 mag = neg ? (0ULL - static_cast<u64>(val)) : static_cast<u64>(val);
    format_uint_impl(out, mag, neg, spec);
}

void format_u64(StrBuf &out, u64 val, const FormatSpec &spec) { format_uint_impl(out, val, false, spec); }

void format_bool(StrBuf &out, bool val, const FormatSpec &spec) {
    if (spec.type != '\0' && spec.type != 's') {
        format_u64(out, val ? 1ULL : 0ULL, spec);
        return;
    }
    const StrView text = val ? StrView("true") : StrView("false");
    emit_aligned(out, StrView(), text, spec, false, false);
}

void format_char(StrBuf &out, char val, const FormatSpec &spec) {
    if (spec.type != '\0' && spec.type != 'c') {
        format_i64(out, static_cast<i64>(static_cast<unsigned char>(val)), spec);
        return;
    }
    emit_aligned(out, StrView(), StrView(&val, 1), spec, false, false);
}

void format_str(StrBuf &out, StrView sv, const FormatSpec &spec) {
    if (spec.precision >= 0 && static_cast<usize>(spec.precision) < sv.size()) {
        sv = sv.substr(0, static_cast<usize>(spec.precision));
    }
    emit_aligned(out, StrView(), sv, spec, false, false);
}

void format_ptr(StrBuf &out, const void *ptr, const FormatSpec &spec) {
    const uptr addr = reinterpret_cast<uptr>(ptr);
    const char *digits_table = "0123456789abcdef";
    char digits_buf[20];
    usize pos = sizeof(digits_buf);
    if (addr == 0) {
        digits_buf[--pos] = '0';
    } else {
        uptr v = addr;
        while (v != 0) {
            digits_buf[--pos] = digits_table[v & 0xFU];
            v >>= 4;
        }
    }
    emit_aligned(out, StrView("0x"), StrView(digits_buf + pos, sizeof(digits_buf) - pos), spec, true, true);
}

std::to_chars_result to_chars_float(char *first, char *last, double abs_val, const FormatSpec &spec) noexcept {
    switch (spec.type) {
        case 'f':
        case 'F': {
            const int prec = spec.precision >= 0 ? static_cast<int>(spec.precision) : 6;
            return std::to_chars(first, last, abs_val, std::chars_format::fixed, prec);
        }
        case 'e':
        case 'E': {
            const int prec = spec.precision >= 0 ? static_cast<int>(spec.precision) : 6;
            return std::to_chars(first, last, abs_val, std::chars_format::scientific, prec);
        }
        case 'g':
        case 'G': {
            const int prec = spec.precision >= 0 ? (spec.precision == 0 ? 1 : static_cast<int>(spec.precision)) : 6;
            return std::to_chars(first, last, abs_val, std::chars_format::general, prec);
        }
        default: {
            if (spec.precision >= 0) {
                const int prec = spec.precision == 0 ? 1 : static_cast<int>(spec.precision);
                return std::to_chars(first, last, abs_val, std::chars_format::general, prec);
            }
            return std::to_chars(first, last, abs_val);
        }
    }
}

void format_f64(StrBuf &out, double val, const FormatSpec &spec) {
    const u64 bits = __builtin_bit_cast(u64, val);
    const bool neg = (bits >> 63) != 0;
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    const u64 sig_bits = bits & ((u64{1} << 52) - 1ULL);
    const bool upper = spec.type == 'F' || spec.type == 'E' || spec.type == 'G';

    char prefix_buf[2];
    usize prefix_len = 0;
    if (neg) {
        prefix_buf[prefix_len++] = '-';
    } else if (spec.sign == '+') {
        prefix_buf[prefix_len++] = '+';
    } else if (spec.sign == ' ') {
        prefix_buf[prefix_len++] = ' ';
    }
    const StrView prefix(prefix_buf, prefix_len);

    if (exp_bits == 0x7FFu) {
        if (sig_bits != 0) {
            emit_aligned(out, prefix, upper ? StrView("NAN") : StrView("nan"), spec, true, false);
        } else {
            emit_aligned(out, prefix, upper ? StrView("INF") : StrView("inf"), spec, true, false);
        }
        return;
    }

    const double abs_val = __builtin_bit_cast(double, bits & 0x7FFFFFFFFFFFFFFFULL);

    char stack_buf[512];
    String heap_buf;
    char *begin_ptr = stack_buf;
    usize len = 0;

    const bool has_float_type =
        spec.type == 'f' || spec.type == 'F' || spec.type == 'e' || spec.type == 'E' || spec.type == 'g' || spec.type == 'G';
    if (!has_float_type && spec.precision < 0) {
        char *end_written = detail::charconv::write_f64_to(stack_buf, abs_val);
        len = static_cast<usize>(end_written - stack_buf);
    } else {
        char *end_ptr = stack_buf + sizeof(stack_buf);
        std::to_chars_result res = to_chars_float(begin_ptr, end_ptr, abs_val, spec);
        if (res.ec == std::errc::value_too_large) {
            usize cap = 1024;
            while (res.ec == std::errc::value_too_large) {
                heap_buf.resize_for_overwrite(cap);
                begin_ptr = heap_buf.data();
                end_ptr = begin_ptr + heap_buf.size();
                res = to_chars_float(begin_ptr, end_ptr, abs_val, spec);
                cap *= 2;
            }
        }
        len = static_cast<usize>(res.ptr - begin_ptr);
    }

    if (upper) {
        for (usize i = 0; i < len; ++i) {
            if (begin_ptr[i] == 'e') {
                begin_ptr[i] = 'E';
            }
        }
    }

    if (spec.alt) {
        const StrView raw(begin_ptr, len);
        if (raw.find('.') == StrView::npos) {
            String alt_str;
            alt_str.reserve(len + 1);
            const usize exp_pos = upper ? raw.find('E') : raw.find('e');
            if (exp_pos == StrView::npos) {
                alt_str.append(raw);
                alt_str.push_back('.');
            } else {
                alt_str.append(raw.substr(0, exp_pos));
                alt_str.push_back('.');
                alt_str.append(raw.substr(exp_pos));
            }
            emit_aligned(out, prefix, alt_str.view(), spec, true, true);
            return;
        }
    }

    emit_aligned(out, prefix, StrView(begin_ptr, len), spec, true, true);
}

void format_arg(StrBuf &out, const detail::FormatArg &arg, const FormatSpec &spec) {
    switch (arg.kind) {
        case detail::FormatArg::Kind::Bool: format_bool(out, arg.b, spec); break;
        case detail::FormatArg::Kind::Char: format_char(out, arg.c, spec); break;
        case detail::FormatArg::Kind::I64: format_i64(out, arg.i, spec); break;
        case detail::FormatArg::Kind::U64: format_u64(out, arg.u, spec); break;
        case detail::FormatArg::Kind::F64: format_f64(out, arg.f, spec); break;
        case detail::FormatArg::Kind::Str: format_str(out, arg.s, spec); break;
        case detail::FormatArg::Kind::Ptr: format_ptr(out, arg.p, spec); break;
        case detail::FormatArg::Kind::Custom: arg.custom.fn(out, arg.custom.ptr, spec); break;
    }
}

bool range_aliases_string(const char *p, usize len, const String &out) noexcept {
    if (!p) return false;
    const uptr lo = reinterpret_cast<uptr>(out.data());
    const uptr hi = lo + out.size() + 1; // NUL-inclusive
    const uptr p_lo = reinterpret_cast<uptr>(p);
    if (len == 0) return p_lo >= lo && p_lo < hi;
    const uptr p_hi = p_lo + len;
    return p_lo < hi && p_hi > lo;
}

bool args_alias_output(const String &out, const void *out_obj, StrView fmt, Span<const detail::FormatArg> args) noexcept {
    if (range_aliases_string(fmt.data(), fmt.size(), out)) return true;
    for (const detail::FormatArg &arg : args) {
        if (arg.kind == detail::FormatArg::Kind::Str) {
            if (range_aliases_string(arg.s.data(), arg.s.size(), out)) return true;
        } else if (arg.kind == detail::FormatArg::Kind::Custom) {
            if (arg.custom.ptr == static_cast<const void *>(base::addressof(out)) || arg.custom.ptr == out_obj) return true;
        }
    }
    return false;
}

void vformat_to_unaliased(StrBuf &out, StrView fmt, Span<const detail::FormatArg> args) {
    const usize n = fmt.size();
    usize i = 0;
    usize lit_start = 0;
    usize arg_idx = 0;

    auto flush_literal = [&](usize end) {
        if (end > lit_start) {
            out.append(fmt.substr(lit_start, end - lit_start));
        }
    };

    while (i < n) {
        const char c = fmt[i];
        if (c == '{') {
            if (i + 1 < n && fmt[i + 1] == '{') {
                flush_literal(i + 1);
                i += 2;
                lit_start = i;
                continue;
            }
            flush_literal(i);
            ++i;
            bool has_spec = false;
            usize spec_start = i;
            if (i < n && fmt[i] == ':') {
                has_spec = true;
                ++i;
                spec_start = i;
            }
            while (i < n && fmt[i] != '}') {
                ++i;
            }
            FormatSpec spec{};
            if (has_spec) {
                detail::parse_format_spec(fmt.substr(spec_start, i - spec_start), spec);
            }
            if (arg_idx < args.size()) {
                format_arg(out, args[arg_idx], spec);
                ++arg_idx;
            }
            if (i < n) {
                ++i;
            }
            lit_start = i;
        } else if (c == '}') {
            if (i + 1 < n && fmt[i + 1] == '}') {
                flush_literal(i + 1);
                i += 2;
                lit_start = i;
                continue;
            }
            ++i;
        } else {
            ++i;
        }
    }

    flush_literal(n);
}

} // namespace

void vformat_to(StrBuf &out, StrView fmt, Span<const detail::FormatArg> args) {
    if (args_alias_output(out.str(), static_cast<const void *>(base::addressof(out)), fmt, args)) {
        StrBuf tmp;
        tmp.reserve(fmt.size() + args.size() * 8);
        vformat_to_unaliased(tmp, fmt, args);
        out.append(tmp.view());
        return;
    }
    vformat_to_unaliased(out, fmt, args);
}

void vformat_to(String &out, StrView fmt, Span<const detail::FormatArg> args) {
    if (args_alias_output(out, static_cast<const void *>(base::addressof(out)), fmt, args)) {
        StrBuf tmp;
        tmp.reserve(fmt.size() + args.size() * 8);
        vformat_to_unaliased(tmp, fmt, args);
        out.append(tmp.view());
        return;
    }
    StrBuf buf(base::move(out));
    auto restore = make_defer([&]() noexcept { out = buf.take(); });
    vformat_to_unaliased(buf, fmt, args);
}

} // namespace base
