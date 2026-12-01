#pragma once

#include "base/span.h"
#include "base/str_view.h"
#include "base/string.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

namespace detail {
struct StrBufAccess;
} // namespace detail

struct StrBuf {
    StrBuf() noexcept = default;

    explicit StrBuf(usize cap) { buf_.reserve(cap); }

    explicit StrBuf(String &&initial) noexcept : buf_(base::move(initial)) {}

    void append(StrView sv) { buf_.append(sv); }

    void append(const char *s, usize n) { buf_.append(s, n); }

    void append(usize count, char ch) { buf_.append(count, ch); }

    void push_back(char ch) { buf_.push_back(ch); }

    [[nodiscard]] StrView view() const noexcept { return buf_.view(); }

    [[nodiscard]] const String &str() const noexcept { return buf_; }

    [[nodiscard]] String take() noexcept { return base::move(buf_); }

    void clear() noexcept { buf_.clear(); }

    void reserve(usize cap) { buf_.reserve(cap); }

    [[nodiscard]] usize size() const noexcept { return buf_.size(); }

    [[nodiscard]] bool empty() const noexcept { return buf_.empty(); }

private:
    friend struct detail::StrBufAccess;
    String buf_{};
};

namespace detail {

struct StrBufAccess {
    static inline String &buffer(StrBuf &b) noexcept { return b.buf_; }
};

} // namespace detail

template <>
struct IsTriviallyRelocatable<StrBuf> : true_type {};

struct FormatSpec {
    char fill = ' ';
    char align = '\0';     // '\0', '<', '>', '^'
    char sign = '\0';      // '\0', '+', '-', ' '
    bool alt = false;      // '#'
    bool zero_pad = false; // '0'
    u16 width = 0;
    i16 precision = -1; // -1 = unset
    char type = '\0';   // '\0', 'd', 'x', 'X', 'o', 'b', 'B', 'f', 'F', 'e', 'E', 'g', 'G', 's', 'p', 'c'
};

template <class T>
struct Formatter;

namespace detail {

template <class T>
concept HasCustomFormatter = requires(StrBuf &out, const T &val, const FormatSpec &spec) { Formatter<T>::format(out, val, spec); };

constexpr bool is_align_char(char c) noexcept { return c == '<' || c == '>' || c == '^'; }

constexpr bool is_digit_char(char c) noexcept { return c >= '0' && c <= '9'; }

constexpr bool is_valid_format_type(char c) noexcept {
    switch (c) {
        case 'd':
        case 'x':
        case 'X':
        case 'o':
        case 'b':
        case 'B':
        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G':
        case 's':
        case 'p':
        case 'c': return true;
        default: return false;
    }
}

constexpr bool parse_format_spec(StrView spec, FormatSpec &out) noexcept {
    out = FormatSpec{};
    const usize n = spec.size();
    usize pos = 0;
    if (n == 0) return true;

    // [fill]align
    if (pos + 1 < n && is_align_char(spec[pos + 1])) {
        if (spec[pos] == '{' || spec[pos] == '}') return false;
        out.fill = spec[pos];
        out.align = spec[pos + 1];
        pos += 2;
    } else if (pos < n && is_align_char(spec[pos])) {
        out.align = spec[pos];
        pos += 1;
    }

    // [sign]
    if (pos < n && (spec[pos] == '+' || spec[pos] == '-' || spec[pos] == ' ')) {
        out.sign = spec[pos];
        pos += 1;
    }

    // [#]
    if (pos < n && spec[pos] == '#') {
        out.alt = true;
        pos += 1;
    }

    // [0]
    if (pos < n && spec[pos] == '0') {
        out.zero_pad = true;
        pos += 1;
    }

    // [width]
    if (pos < n && spec[pos] >= '1' && spec[pos] <= '9') {
        u32 w = 0;
        while (pos < n && is_digit_char(spec[pos])) {
            w = w * 10u + static_cast<u32>(spec[pos] - '0');
            if (w > 65535u) return false;
            pos += 1;
        }
        out.width = static_cast<u16>(w);
    }

    // [.precision]
    if (pos < n && spec[pos] == '.') {
        pos += 1;
        if (pos >= n || !is_digit_char(spec[pos])) return false;
        u32 p = 0;
        while (pos < n && is_digit_char(spec[pos])) {
            p = p * 10u + static_cast<u32>(spec[pos] - '0');
            if (p > 32767u) return false;
            pos += 1;
        }
        out.precision = static_cast<i16>(p);
    }

    // [type]
    if (pos < n) {
        if (!is_valid_format_type(spec[pos])) return false;
        out.type = spec[pos];
        pos += 1;
    }

    return pos == n;
}

// Non-constexpr sink: invoking it inside consteval triggers a compile-time diagnostic.
inline void format_string_error(const char *) noexcept {}

constexpr void validate_format_string(StrView fmt, usize arg_count) {
    const usize n = fmt.size();
    usize i = 0;
    usize placeholders = 0;

    while (i < n) {
        const char c = fmt[i];
        if (c == '{') {
            if (i + 1 < n && fmt[i + 1] == '{') {
                i += 2;
                continue;
            }
            ++i;
            bool has_spec = false;
            usize spec_start = i;
            if (i < n && fmt[i] == ':') {
                has_spec = true;
                ++i;
                spec_start = i;
            } else if (i < n && fmt[i] != '}') {
                format_string_error("unexpected characters before ':' or '}' in format string");
            }
            while (i < n && fmt[i] != '}') {
                if (fmt[i] == '{') {
                    format_string_error("unescaped '{' inside format spec");
                }
                ++i;
            }
            if (i >= n) {
                format_string_error("unmatched '{' in format string");
            }
            if (has_spec) {
                FormatSpec parsed{};
                if (!parse_format_spec(fmt.substr(spec_start, i - spec_start), parsed)) {
                    format_string_error("malformed format specification");
                }
            }
            ++placeholders;
            ++i;
        } else if (c == '}') {
            if (i + 1 < n && fmt[i + 1] == '}') {
                i += 2;
                continue;
            }
            format_string_error("unmatched '}' in format string");
        } else {
            ++i;
        }
    }

    if (placeholders != arg_count) {
        format_string_error("format placeholder count does not match argument count");
    }
}

struct FormatArg {
    enum class Kind : u8 {
        Bool,
        Char,
        I64,
        U64,
        F64,
        Str,
        Ptr,
        Custom,
    };

    struct CustomRef {
        const void *ptr;
        void (*fn)(StrBuf &, const void *, const FormatSpec &);
    };

    Kind kind = Kind::Ptr;

    union {
        bool b;
        char c;
        i64 i;
        u64 u;
        double f;
        StrView s;
        const void *p;
        CustomRef custom;
    };

    constexpr FormatArg() noexcept : kind(Kind::Ptr), p(nullptr) {}
};

template <class T>
[[nodiscard]] inline FormatArg make_format_arg(const T &val) noexcept {
    using U = remove_cv_t<T>;
    FormatArg arg;
    if constexpr (HasCustomFormatter<U>) {
        arg.kind = FormatArg::Kind::Custom;
        arg.custom = {
            static_cast<const void *>(base::addressof(val)),
            [](StrBuf &out, const void *ptr, const FormatSpec &spec) { Formatter<U>::format(out, *static_cast<const U *>(ptr), spec); },
        };
    } else if constexpr (SameAs<U, bool>) {
        arg.kind = FormatArg::Kind::Bool;
        arg.b = val;
    } else if constexpr (SameAs<U, char>) {
        arg.kind = FormatArg::Kind::Char;
        arg.c = val;
    } else if constexpr (Integral<U>) {
        if constexpr (is_signed_v<U>) {
            arg.kind = FormatArg::Kind::I64;
            arg.i = static_cast<i64>(val);
        } else {
            arg.kind = FormatArg::Kind::U64;
            arg.u = static_cast<u64>(val);
        }
    } else if constexpr (FloatingPoint<U>) {
        arg.kind = FormatArg::Kind::F64;
        arg.f = static_cast<double>(val);
    } else if constexpr (SameAs<U, nullptr_t>) {
        arg.kind = FormatArg::Kind::Ptr;
        arg.p = nullptr;
    } else if constexpr (SameAs<U, const char *> || SameAs<U, char *>) {
        arg.kind = FormatArg::Kind::Str;
        arg.s = StrView(val);
    } else if constexpr (is_bounded_array_v<U> && SameAs<remove_cv_t<remove_extent_t<U>>, char>) {
        arg.kind = FormatArg::Kind::Str;
        arg.s = StrView(static_cast<const char *>(val));
    } else if constexpr (SameAs<U, StrView>) {
        arg.kind = FormatArg::Kind::Str;
        arg.s = val;
    } else if constexpr (SameAs<U, String>) {
        arg.kind = FormatArg::Kind::Str;
        arg.s = val.view();
    } else if constexpr (is_convertible_v<const U &, StrView>) {
        arg.kind = FormatArg::Kind::Str;
        arg.s = static_cast<StrView>(val);
    } else if constexpr (SameAs<U, const void *> || SameAs<U, void *>) {
        arg.kind = FormatArg::Kind::Ptr;
        arg.p = val;
    } else {
        static_assert(always_false_v<U>, "Type is not formattable; specialize base::Formatter<T>");
    }
    return arg;
}

} // namespace detail

template <class... Args>
struct FormatString {
    StrView str;

    template <usize N>
    consteval FormatString(const char (&lit)[N]) : str(lit, N > 0 && lit[N - 1] == '\0' ? N - 1 : N) {
        detail::validate_format_string(str, sizeof...(Args));
    }

    consteval FormatString(StrView sv) : str(sv) { detail::validate_format_string(str, sizeof...(Args)); }
};

void vformat_to(StrBuf &out, StrView fmt, Span<const detail::FormatArg> args);
void vformat_to(String &out, StrView fmt, Span<const detail::FormatArg> args);

template <class... Args>
inline void format_to(StrBuf &out, FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    if constexpr (sizeof...(Args) == 0) {
        vformat_to(out, fmt.str, Span<const detail::FormatArg>());
    } else {
        const detail::FormatArg arg_arr[sizeof...(Args)] = {detail::make_format_arg(args)...};
        vformat_to(out, fmt.str, Span<const detail::FormatArg>(arg_arr, sizeof...(Args)));
    }
}

template <class... Args>
inline void format_to(String &out, FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    if constexpr (sizeof...(Args) == 0) {
        vformat_to(out, fmt.str, Span<const detail::FormatArg>());
    } else {
        const detail::FormatArg arg_arr[sizeof...(Args)] = {detail::make_format_arg(args)...};
        vformat_to(out, fmt.str, Span<const detail::FormatArg>(arg_arr, sizeof...(Args)));
    }
}

template <class... Args>
[[nodiscard]] inline String format(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8);
    format_to(buf, fmt, args...);
    return buf.take();
}

} // namespace base
