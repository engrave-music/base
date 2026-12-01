#include "base/json.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>

#include "base/algo.h"
#include "base/alloc.h"

namespace base {

namespace {

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "base::json SWAR requires little-endian byte order");

constexpr StrView kUtf8Replacement = "\xEF\xBF\xBD";
constexpr char kLowerHex[] = "0123456789abcdef";

constexpr char kDigits100[201] = "00010203040506070809"
                                 "10111213141516171819"
                                 "20212223242526272829"
                                 "30313233343536373839"
                                 "40414243444546474849"
                                 "50515253545556575859"
                                 "60616263646566676869"
                                 "70717273747576777879"
                                 "80818283848586878889"
                                 "90919293949596979899";

constexpr u64 kRepeat01 = 0x0101010101010101ULL;
constexpr u64 kRepeat20 = 0x2020202020202020ULL;
constexpr u64 kRepeat80 = 0x8080808080808080ULL;
constexpr u64 kRepeatQuote = 0x2222222222222222ULL;
constexpr u64 kRepeatBackslash = 0x5C5C5C5C5C5C5C5CULL;
constexpr u64 kRepeatSlash = 0x2F2F2F2F2F2F2F2FULL;
constexpr u64 kRepeatDel = 0x7F7F7F7F7F7F7F7FULL;
constexpr u64 kRepeatSpace = 0x2020202020202020ULL;

inline u64 load_u64_unaligned(const char *p) noexcept {
    u64 w = 0;
    __builtin_memcpy(&w, p, 8);
    return w;
}

constexpr u64 swar_has_zero(u64 x) noexcept { return (x - kRepeat01) & ~x & kRepeat80; }

constexpr u64 swar_has_byte(u64 w, u64 broadcast) noexcept { return swar_has_zero(w ^ broadcast); }

// Non-zero iff any byte in w is >= 0x80, < 0x20, '"', or '\\'.
// On little-endian, (__builtin_ctzll(mask) >> 3) is the exact index of the first such byte.
constexpr u64 swar_string_stop(u64 w) noexcept {
    const u64 high = w & kRepeat80;
    const u64 ctrl = (w - kRepeat20) & ~w & kRepeat80;
    const u64 quote = swar_has_byte(w, kRepeatQuote);
    const u64 bslash = swar_has_byte(w, kRepeatBackslash);
    return high | ctrl | quote | bslash;
}

// Returns the byte length of a valid UTF-8 sequence starting at i, or the
// length of the maximal ill-formed subpart to replace with a single U+FFFD.
usize utf8_step(StrView text, usize i, bool &valid) noexcept {
    const u8 byte = static_cast<u8>(text[i]);
    if (byte < 0x80u) {
        valid = true;
        return 1;
    }
    usize length = 0;
    u8 low = 0x80u;
    u8 high = 0xBFu;
    if (byte >= 0xC2u && byte <= 0xDFu) {
        length = 2;
    } else if (byte == 0xE0u) {
        length = 3;
        low = 0xA0u;
    } else if (byte >= 0xE1u && byte <= 0xECu) {
        length = 3;
    } else if (byte == 0xEDu) {
        length = 3;
        high = 0x9Fu;
    } else if (byte >= 0xEEu && byte <= 0xEFu) {
        length = 3;
    } else if (byte == 0xF0u) {
        length = 4;
        low = 0x90u;
    } else if (byte >= 0xF1u && byte <= 0xF3u) {
        length = 4;
    } else if (byte == 0xF4u) {
        length = 4;
        high = 0x8Fu;
    } else {
        valid = false;
        return 1;
    }
    for (usize offset = 1; offset < length; ++offset) {
        if (i + offset >= text.size()) {
            valid = false;
            return offset;
        }
        const u8 next = static_cast<u8>(text[i + offset]);
        const u8 min_b = (offset == 1) ? low : 0x80u;
        const u8 max_b = (offset == 1) ? high : 0xBFu;
        if (next < min_b || next > max_b) {
            valid = false;
            return offset;
        }
    }
    valid = true;
    return length;
}

usize find_invalid_utf8(StrView text) noexcept {
    const char *const p = text.data();
    const usize n = text.size();
    usize i = 0;
    while (i < n) {
        while (i + 8 <= n) {
            const u64 hi = load_u64_unaligned(p + i) & kRepeat80;
            if (hi != 0) {
                i += static_cast<usize>(__builtin_ctzll(hi)) >> 3;
                break;
            }
            i += 8;
        }
        if (i >= n) break;
        if (static_cast<u8>(p[i]) < 0x80u) {
            ++i;
            continue;
        }
        bool valid = false;
        const usize step = utf8_step(text, i, valid);
        if (!valid) return i;
        i += step;
    }
    return StrView::npos;
}

constexpr bool is_ws(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

constexpr int hex_digit_value(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

void append_utf8_codepoint(String &out, u32 cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        char buf[2];
        buf[0] = static_cast<char>(0xC0u | (cp >> 6));
        buf[1] = static_cast<char>(0x80u | (cp & 0x3Fu));
        out.append(buf, 2);
    } else if (cp <= 0xFFFFu) {
        char buf[3];
        buf[0] = static_cast<char>(0xE0u | (cp >> 12));
        buf[1] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        buf[2] = static_cast<char>(0x80u | (cp & 0x3Fu));
        out.append(buf, 3);
    } else {
        char buf[4];
        buf[0] = static_cast<char>(0xF0u | (cp >> 18));
        buf[1] = static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu));
        buf[2] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        buf[3] = static_cast<char>(0x80u | (cp & 0x3Fu));
        out.append(buf, 4);
    }
}

bool eq_i64_f64(i64 i, f64 d) noexcept {
    if (!std::isfinite(d) || std::trunc(d) != d) return false;
    if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) return false;
    return static_cast<i64>(d) == i;
}

bool eq_u64_f64(u64 u, f64 d) noexcept {
    if (!std::isfinite(d) || std::trunc(d) != d) return false;
    if (d < 0.0 || d >= 18446744073709551616.0) return false;
    return static_cast<u64>(d) == u;
}

bool view_aliases_string(StrView sv, const String &s) noexcept {
    if (!sv.data() || sv.empty()) return false;
    const uptr lo = reinterpret_cast<uptr>(s.data());
    const uptr hi = lo + s.size() + 1;
    const uptr p_lo = reinterpret_cast<uptr>(sv.data());
    const uptr p_hi = p_lo + sv.size();
    return p_lo < hi && p_hi > lo;
}

void append_decimal_u64(StrBuf &out, u64 v) {
    char buf[24];
    usize pos = sizeof(buf);
    while (v >= 100u) {
        const u64 idx = (v % 100u) * 2u;
        v /= 100u;
        buf[--pos] = kDigits100[idx + 1];
        buf[--pos] = kDigits100[idx];
    }
    if (v >= 10u) {
        const u64 idx = v * 2u;
        buf[--pos] = kDigits100[idx + 1];
        buf[--pos] = kDigits100[idx];
    } else {
        buf[--pos] = static_cast<char>('0' + v);
    }
    out.append(buf + pos, sizeof(buf) - pos);
}

void append_decimal_i64(StrBuf &out, i64 v) {
    if (v < 0) {
        out.push_back('-');
        const u64 mag = 0ULL - static_cast<u64>(v);
        append_decimal_u64(out, mag);
    } else {
        append_decimal_u64(out, static_cast<u64>(v));
    }
}

usize next_pow2(usize n) noexcept {
    usize p = 1;
    while (p < n) p <<= 1;
    return p;
}

inline usize hash_slot(StrView key, usize mask) noexcept {
    u64 h = key.hash();
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    return static_cast<usize>(h) & mask;
}

template <class Idx>
void dedup_hash_impl(Pair<String, Json> *data, usize &size) {
    constexpr Idx kEmpty = static_cast<Idx>(-1);
    const usize table_size = next_pow2(size) << 1;
    const usize mask = table_size - 1;
    SmallVec<Idx, 64> table(table_size, kEmpty);

    usize write = 0;
    for (usize read = 0; read < size; ++read) {
        const StrView k = data[read].first.view();
        usize slot = hash_slot(k, mask);
        for (;;) {
            const Idx idx = table[slot];
            if (idx == kEmpty) {
                if (write != read) {
                    data[write] = base::move(data[read]);
                }
                table[slot] = static_cast<Idx>(write);
                ++write;
                break;
            }
            if (data[idx].first.view() == k) {
                data[idx].second = base::move(data[read].second);
                break;
            }
            slot = (slot + 1) & mask;
        }
    }
    if (write < size) {
        base::destroy_n(data + write, size - write);
        size = write;
    }
}

template <class Idx>
void sort_keys_indexed_impl(Pair<String, Json> *&data, usize &size, usize &cap_and_flags, usize sorted_flag, usize cap_mask) {
    using Entry = Pair<String, Json>;
    SmallVec<Idx, 64> order;
    order.reserve(size);
    for (usize i = 0; i < size; ++i) {
        order.push_back(static_cast<Idx>(i));
    }
    base::sort(order.begin(), order.end(), [data](Idx a, Idx b) noexcept {
        const int cmp = data[a].first.view().compare(data[b].first.view());
        return cmp != 0 ? (cmp < 0) : (a < b);
    });

    const usize cur_cap = cap_and_flags & cap_mask;
    void *mem = base::alloc_bytes(cur_cap * sizeof(Entry), alignof(Entry));
    if (!mem) base::oom_abort();
    Entry *new_data = static_cast<Entry *>(mem);

    usize out_i = 0;
    for (usize i = 0; i < size; ++i) {
        const usize src_i = static_cast<usize>(order[i]);
        if (i + 1 < size && data[src_i].first.view() == data[order[i + 1]].first.view()) {
            base::destroy_at(data + src_i);
        } else {
            base::construct_at(new_data + out_i, base::move(data[src_i]));
            base::destroy_at(data + src_i);
            ++out_i;
        }
    }
    base::free_bytes(data, cur_cap * sizeof(Entry), alignof(Entry));
    data = new_data;
    size = out_i;
    cap_and_flags = cur_cap | sorted_flag;
}

bool objects_equal(const JsonObject &oa, const JsonObject &ob, bool order_sensitive) noexcept {
    const usize n = oa.size();
    if (n != ob.size()) return false;
    if (n == 0) return true;

    const auto *oa_data = oa.data();
    const auto *ob_data = ob.data();

    if (order_sensitive || (oa.is_sorted() && ob.is_sorted())) {
        for (usize i = 0; i < n; ++i) {
            if (oa_data[i].first != ob_data[i].first || !json_equal(oa_data[i].second, ob_data[i].second, order_sensitive)) {
                return false;
            }
        }
        return true;
    }

    if (n > 32 && n < 0x7FFFFFFFu) {
        const usize table_size = next_pow2(n) << 1;
        if (u32 *table = base::alloc_array<u32>(table_size)) {
            auto free_guard = base::make_defer([table, table_size]() noexcept { base::free_array(table, table_size); });
            constexpr u32 kEmpty = 0xFFFFFFFFu;
            constexpr u32 kMatchedBit = 0x80000000u;
            const usize mask = table_size - 1;
            base::mem_set(table, 0xFF, table_size * sizeof(u32));

            bool ob_has_dup = false;
            for (usize i = 0; i < n; ++i) {
                const StrView k = ob_data[i].first.view();
                usize slot = hash_slot(k, mask);
                for (;;) {
                    const u32 cur = table[slot];
                    if (cur == kEmpty) {
                        table[slot] = static_cast<u32>(i);
                        break;
                    }
                    if (ob_data[cur].first.view() == k) {
                        ob_has_dup = true;
                        break;
                    }
                    slot = (slot + 1) & mask;
                }
                if (ob_has_dup) break;
            }

            if (!ob_has_dup) {
                for (usize i = 0; i < n; ++i) {
                    const StrView k = oa_data[i].first.view();
                    usize slot = hash_slot(k, mask);
                    for (;;) {
                        const u32 cur = table[slot];
                        if (cur == kEmpty) return false;
                        const u32 idx = cur & ~kMatchedBit;
                        if (ob_data[idx].first.view() == k) {
                            if ((cur & kMatchedBit) != 0) return false;
                            table[slot] = idx | kMatchedBit;
                            if (!json_equal(oa_data[i].second, ob_data[idx].second, false)) return false;
                            break;
                        }
                        slot = (slot + 1) & mask;
                    }
                }
                return true;
            }
        }
    }

    SmallVec<u8, 64> matched(n, 0);
    if (ob.is_sorted()) {
        for (usize i = 0; i < n; ++i) {
            const auto it = ob.find(oa_data[i].first.view());
            if (it == ob.end()) return false;
            const usize j = static_cast<usize>(it - ob_data);
            if (matched[j] || !json_equal(oa_data[i].second, it->second, false)) return false;
            matched[j] = 1;
        }
        return true;
    }
    for (usize i = 0; i < n; ++i) {
        const StrView k = oa_data[i].first.view();
        bool found = false;
        for (usize j = 0; j < n; ++j) {
            if (!matched[j] && ob_data[j].first.view() == k && json_equal(oa_data[i].second, ob_data[j].second, false)) {
                matched[j] = 1;
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

} // namespace

// --- UTF-8 helpers ---

bool is_valid_utf8(StrView text) noexcept { return find_invalid_utf8(text) == StrView::npos; }

String repair_utf8(StrView text) {
    const char *const p = text.data();
    const usize n = text.size();
    String out;
    out.reserve(n);
    usize chunk_start = 0;
    for (usize i = 0; i < n;) {
        while (i + 8 <= n) {
            const u64 hi = load_u64_unaligned(p + i) & kRepeat80;
            if (hi != 0) {
                i += static_cast<usize>(__builtin_ctzll(hi)) >> 3;
                break;
            }
            i += 8;
        }
        if (i >= n) break;
        if (static_cast<u8>(p[i]) < 0x80u) {
            ++i;
            continue;
        }
        bool valid = false;
        const usize step = utf8_step(text, i, valid);
        if (valid) {
            i += step;
        } else {
            if (i > chunk_start) {
                out.append(p + chunk_start, i - chunk_start);
            }
            out.append(kUtf8Replacement);
            i += step;
            chunk_start = i;
        }
    }
    if (n > chunk_start) {
        out.append(p + chunk_start, n - chunk_start);
    }
    return out;
}

// --- Error diagnostics ---

StrView json_error_code_name(JsonErrorCode code) noexcept {
    switch (code) {
        case JsonErrorCode::None: return "None";
        case JsonErrorCode::UnexpectedEof: return "UnexpectedEof";
        case JsonErrorCode::UnexpectedChar: return "UnexpectedChar";
        case JsonErrorCode::TrailingContent: return "TrailingContent";
        case JsonErrorCode::InvalidSyntax: return "InvalidSyntax";
        case JsonErrorCode::InvalidString: return "InvalidString";
        case JsonErrorCode::InvalidEscape: return "InvalidEscape";
        case JsonErrorCode::InvalidSurrogate: return "InvalidSurrogate";
        case JsonErrorCode::InvalidUtf8: return "InvalidUtf8";
        case JsonErrorCode::InvalidNumber: return "InvalidNumber";
        case JsonErrorCode::NumberOutOfRange: return "NumberOutOfRange";
        case JsonErrorCode::DepthExceeded: return "DepthExceeded";
        case JsonErrorCode::ExpectedNull: return "ExpectedNull";
        case JsonErrorCode::ExpectedBool: return "ExpectedBool";
        case JsonErrorCode::ExpectedNumber: return "ExpectedNumber";
        case JsonErrorCode::ExpectedInt: return "ExpectedInt";
        case JsonErrorCode::ExpectedString: return "ExpectedString";
        case JsonErrorCode::ExpectedArray: return "ExpectedArray";
        case JsonErrorCode::ExpectedObject: return "ExpectedObject";
        case JsonErrorCode::MissingKey: return "MissingKey";
        case JsonErrorCode::UnknownKey: return "UnknownKey";
        case JsonErrorCode::DuplicateKey: return "DuplicateKey";
        case JsonErrorCode::ConstraintViolated: return "ConstraintViolated";
    }
    return "Unknown";
}

namespace {

struct SourceLocation {
    usize line = 1;
    usize col = 1;
    usize line_start = 0;
    usize line_end = 0;
    usize off = 0;
};

SourceLocation locate_offset(StrView input, usize offset) noexcept {
    const usize off = offset <= input.size() ? offset : input.size();
    usize line = 1;
    usize line_start = 0;
    for (usize i = 0; i < off; ++i) {
        if (input[i] == '\n') {
            ++line;
            line_start = i + 1;
        }
    }
    usize line_end = line_start;
    while (line_end < input.size() && input[line_end] != '\n') {
        ++line_end;
    }
    if (line_end > line_start && input[line_end - 1] == '\r') {
        --line_end;
    }
    return SourceLocation{line, (off - line_start) + 1, line_start, line_end, off};
}

void append_error_snippet(StrBuf &out, StrView input, const SourceLocation &loc) {
    const StrView full_line(input.data() + loc.line_start, loc.line_end - loc.line_start);
    const usize caret_raw = (loc.off - loc.line_start <= full_line.size()) ? (loc.off - loc.line_start) : full_line.size();

    constexpr usize kMaxLineDisplay = 160;
    constexpr usize kHalfWindow = 80;
    usize win_start = 0;
    usize win_end = full_line.size();
    bool clipped_left = false;
    bool clipped_right = false;
    if (full_line.size() > kMaxLineDisplay) {
        win_start = caret_raw > kHalfWindow ? (caret_raw - kHalfWindow) : 0;
        win_end = win_start + kMaxLineDisplay;
        if (win_end > full_line.size()) {
            win_end = full_line.size();
            win_start = win_end - kMaxLineDisplay;
        }
        clipped_left = win_start > 0;
        clipped_right = win_end < full_line.size();
    }

    out.push_back('\n');
    if (clipped_left) out.append("...");
    out.append(full_line.substr(win_start, win_end - win_start));
    if (clipped_right) out.append("...");
    out.push_back('\n');

    if (clipped_left) out.append("   ");
    for (usize i = win_start; i < caret_raw; ++i) {
        out.push_back(full_line[i] == '\t' ? '\t' : ' ');
    }
    out.push_back('^');
}

} // namespace

String format_json_error(const JsonError &err, StrView input) {
    const SourceLocation loc = locate_offset(input, err.offset);
    const StrView code_name = json_error_code_name(err.code);

    StrBuf out;
    if (err.detail.empty()) {
        format_to(out, "{}:{}: {}", loc.line, loc.col, code_name);
    } else {
        format_to(out, "{}:{}: {}: {}", loc.line, loc.col, code_name, err.detail);
    }
    append_error_snippet(out, input, loc);
    return out.take();
}

void JsonDecodeError::prepend_field(StrView name) {
    if (name.empty()) return;
    if (path.empty()) {
        path.assign(name);
        return;
    }
    const bool needs_dot = path[0] != '[';
    String next;
    next.reserve(name.size() + (needs_dot ? 1u : 0u) + path.size());
    next.append(name);
    if (needs_dot) next.push_back('.');
    next.append(path.view());
    path = base::move(next);
}

void JsonDecodeError::prepend_index(usize index) {
    StrBuf buf;
    buf.push_back('[');
    append_decimal_u64(buf, static_cast<u64>(index));
    buf.push_back(']');
    if (!path.empty()) {
        if (path[0] != '[') buf.push_back('.');
        buf.append(path.view());
    }
    path = buf.take();
}

String format_json_error(const JsonDecodeError &err, StrView input) {
    const StrView code_name = json_error_code_name(err.code);
    StrBuf out;
    if (!input.empty()) {
        const SourceLocation loc = locate_offset(input, err.offset);
        format_to(out, "{}:{}: {}", loc.line, loc.col, code_name);
        if (!err.path.empty()) format_to(out, " at {}", err.path.view());
        if (!err.detail.empty()) format_to(out, ": {}", err.detail.view());
        append_error_snippet(out, input, loc);
    } else {
        out.append(code_name);
        if (!err.path.empty()) format_to(out, " at {}", err.path.view());
        if (!err.detail.empty()) format_to(out, ": {}", err.detail.view());
    }
    return out.take();
}

// --- Json DOM ---

Json::Json(const Json &other) : kind_(other.kind_) {
    switch (other.kind_) {
        case JsonKind::Null: break;
        case JsonKind::Bool: storage_.b = other.storage_.b; break;
        case JsonKind::Int: storage_.i = other.storage_.i; break;
        case JsonKind::Uint: storage_.u = other.storage_.u; break;
        case JsonKind::Double: storage_.d = other.storage_.d; break;
        case JsonKind::String: base::construct_at(&storage_.s, other.storage_.s); break;
        case JsonKind::Array: base::construct_at(&storage_.arr, other.storage_.arr); break;
        case JsonKind::Object: base::construct_at(&storage_.obj, other.storage_.obj); break;
    }
}

void Json::move_init_from(Json &&other) noexcept {
    kind_ = other.kind_;
    switch (other.kind_) {
        case JsonKind::Null: break;
        case JsonKind::Bool: storage_.b = other.storage_.b; break;
        case JsonKind::Int: storage_.i = other.storage_.i; break;
        case JsonKind::Uint: storage_.u = other.storage_.u; break;
        case JsonKind::Double: storage_.d = other.storage_.d; break;
        case JsonKind::String:
            base::construct_at(&storage_.s, base::move(other.storage_.s));
            base::destroy_at(&other.storage_.s);
            break;
        case JsonKind::Array:
            base::construct_at(&storage_.arr, base::move(other.storage_.arr));
            base::destroy_at(&other.storage_.arr);
            break;
        case JsonKind::Object:
            base::construct_at(&storage_.obj, base::move(other.storage_.obj));
            base::destroy_at(&other.storage_.obj);
            break;
    }
    other.kind_ = JsonKind::Null;
}

Json::Json(Json &&other) noexcept { move_init_from(base::move(other)); }

void Json::destroy() noexcept {
    switch (kind_) {
        case JsonKind::String: base::destroy_at(&storage_.s); break;
        case JsonKind::Array: base::destroy_at(&storage_.arr); break;
        case JsonKind::Object: base::destroy_at(&storage_.obj); break;
        case JsonKind::Null:
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: break;
    }
    kind_ = JsonKind::Null;
}

void Json::swap(Json &other) noexcept {
    if (this == &other) return;
    Json tmp(base::move(*this));
    move_init_from(base::move(other));
    other.move_init_from(base::move(tmp));
}

Json *Json::find(StrView key) noexcept {
    if (kind_ != JsonKind::Object) return nullptr;
    return storage_.obj.find_value(key);
}

const Json *Json::find(StrView key) const noexcept {
    if (kind_ != JsonKind::Object) return nullptr;
    return storage_.obj.find_value(key);
}

usize Json::size() const noexcept {
    switch (kind_) {
        case JsonKind::String: return storage_.s.size();
        case JsonKind::Array: return storage_.arr.size();
        case JsonKind::Object: return storage_.obj.size();
        case JsonKind::Null:
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: return 0;
    }
    return 0;
}

bool Json::empty() const noexcept {
    switch (kind_) {
        case JsonKind::Null: return true;
        case JsonKind::String: return storage_.s.empty();
        case JsonKind::Array: return storage_.arr.empty();
        case JsonKind::Object: return storage_.obj.empty();
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: return false;
    }
    return true;
}

// --- JsonArray ---

JsonArray::JsonArray(const JsonArray &other) {
    const usize n = other.size_;
    if (n == 0) return;
    void *mem = base::alloc_bytes(n * sizeof(Json), alignof(Json));
    if (!mem) base::oom_abort();
    Json *dst = static_cast<Json *>(mem);
    usize constructed = 0;
    auto guard = base::make_defer([dst, n, &constructed]() noexcept {
        base::destroy_n(dst, constructed);
        base::free_bytes(dst, n * sizeof(Json), alignof(Json));
    });
    for (; constructed < n; ++constructed) {
        base::construct_at(dst + constructed, other.data_[constructed]);
    }
    guard.dismiss();
    data_ = dst;
    size_ = n;
    cap_ = n;
}

void JsonArray::destroy_nonempty() noexcept {
    base::destroy_n(data_, size_);
    base::free_bytes(data_, cap_ * sizeof(Json), alignof(Json));
}

void JsonArray::clear() noexcept {
    if (size_ > 0) {
        base::destroy_n(data_, size_);
        size_ = 0;
    }
}

usize JsonArray::grow_capacity(usize min_cap) const noexcept {
    constexpr usize kMax = max_size();
    if (min_cap > kMax) return 0;
    if (cap_ == 0) {
        constexpr usize kInit = 4;
        const usize c = min_cap > kInit ? min_cap : kInit;
        return c > kMax ? kMax : c;
    }
    const usize half = cap_ >> 1;
    usize grown = (half > kMax - cap_) ? kMax : (cap_ + half);
    if (grown < min_cap) grown = min_cap;
    return grown;
}

void JsonArray::reallocate_to(usize new_cap) {
    if (new_cap == 0 || new_cap > max_size()) base::oom_abort();
    void *mem = base::alloc_bytes(new_cap * sizeof(Json), alignof(Json));
    if (!mem) base::oom_abort();
    Json *new_data = static_cast<Json *>(mem);
    for (usize i = 0; i < size_; ++i) {
        base::construct_at(new_data + i, base::move(data_[i]));
        base::destroy_at(data_ + i);
    }
    if (data_) {
        base::free_bytes(data_, cap_ * sizeof(Json), alignof(Json));
    }
    data_ = new_data;
    cap_ = new_cap;
}

void JsonArray::reserve(usize n) {
    if (n <= cap_) return;
    reallocate_to(grow_capacity(n));
}

void JsonArray::push_back(const Json &value) { base::ignore = emplace_back(value); }

void JsonArray::push_back(Json &&value) { base::ignore = emplace_back(base::move(value)); }

void JsonArray::pop_back() noexcept {
    detail::debug_assert(size_ > 0);
    --size_;
    base::destroy_at(data_ + size_);
}

bool operator==(const JsonArray &lhs, const JsonArray &rhs) noexcept {
    if (lhs.size() != rhs.size()) return false;
    for (usize i = 0; i < lhs.size(); ++i) {
        if (!json_equal(lhs[i], rhs[i], false)) return false;
    }
    return true;
}

// --- JsonObject ---

JsonObject::JsonObject(const JsonObject &other) : cap_and_flags_(other.cap_and_flags_ & kSortedFlag) {
    const usize n = other.size_;
    if (n == 0) return;
    void *mem = base::alloc_bytes(n * sizeof(value_type), alignof(value_type));
    if (!mem) base::oom_abort();
    value_type *dst = static_cast<value_type *>(mem);
    usize constructed = 0;
    auto guard = base::make_defer([dst, n, &constructed]() noexcept {
        base::destroy_n(dst, constructed);
        base::free_bytes(dst, n * sizeof(value_type), alignof(value_type));
    });
    for (; constructed < n; ++constructed) {
        base::construct_at(dst + constructed, other.data_[constructed]);
    }
    guard.dismiss();
    data_ = dst;
    size_ = n;
    cap_and_flags_ = n | (other.cap_and_flags_ & kSortedFlag);
}

void JsonObject::destroy_nonempty() noexcept {
    base::destroy_n(data_, size_);
    base::free_bytes(data_, capacity() * sizeof(value_type), alignof(value_type));
}

void JsonObject::clear() noexcept {
    if (size_ > 0) {
        base::destroy_n(data_, size_);
        size_ = 0;
    }
}

usize JsonObject::grow_capacity(usize min_cap) const noexcept {
    constexpr usize kMax = max_size();
    if (min_cap > kMax) return 0;
    const usize cur = capacity();
    if (cur == 0) {
        constexpr usize kInit = 4;
        const usize c = min_cap > kInit ? min_cap : kInit;
        return c > kMax ? kMax : c;
    }
    const usize half = cur >> 1;
    usize grown = (half > kMax - cur) ? kMax : (cur + half);
    if (grown < min_cap) grown = min_cap;
    return grown;
}

void JsonObject::reallocate_to(usize new_cap) {
    if (new_cap == 0 || new_cap > max_size()) base::oom_abort();
    const usize cur_cap = capacity();
    void *mem = base::alloc_bytes(new_cap * sizeof(value_type), alignof(value_type));
    if (!mem) base::oom_abort();
    value_type *new_data = static_cast<value_type *>(mem);
    for (usize i = 0; i < size_; ++i) {
        base::construct_at(new_data + i, base::move(data_[i]));
        base::destroy_at(data_ + i);
    }
    if (data_) {
        base::free_bytes(data_, cur_cap * sizeof(value_type), alignof(value_type));
    }
    data_ = new_data;
    cap_and_flags_ = (cap_and_flags_ & kSortedFlag) | new_cap;
}

void JsonObject::reserve(usize n) {
    if (n <= capacity()) return;
    reallocate_to(grow_capacity(n));
}

JsonObject::value_type *JsonObject::insert_at(usize idx, String key, Json value) {
    if (size_ == capacity()) {
        reallocate_to(grow_capacity(size_ + 1));
    }
    for (usize i = size_; i > idx; --i) {
        base::construct_at(data_ + i, base::move(data_[i - 1]));
        base::destroy_at(data_ + i - 1);
    }
    value_type *slot = base::construct_at(data_ + idx, value_type{base::move(key), base::move(value)});
    ++size_;
    return slot;
}

JsonObject::iterator JsonObject::find(StrView key) noexcept {
    if (is_sorted()) {
        iterator it =
            base::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) return it;
        return end();
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) return data_ + i;
    }
    return end();
}

JsonObject::const_iterator JsonObject::find(StrView key) const noexcept {
    if (is_sorted()) {
        const_iterator it =
            base::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) return it;
        return end();
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) return data_ + i;
    }
    return end();
}

Json &JsonObject::operator[](StrView key) {
    if (is_sorted()) {
        iterator it =
            base::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) return it->second;
        const usize idx = static_cast<usize>(it - data_);
        // Copy key before possible reallocation (key may alias a string inside *this).
        String owned_key(key);
        return insert_at(idx, base::move(owned_key), Json{})->second;
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) return data_[i].second;
    }
    String owned_key(key);
    return insert_at(size_, base::move(owned_key), Json{})->second;
}

Json &JsonObject::insert_or_assign(StrView key, Json value) {
    if (is_sorted()) {
        iterator it =
            base::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) {
            it->second = base::move(value);
            return it->second;
        }
        const usize idx = static_cast<usize>(it - data_);
        String owned_key(key);
        return insert_at(idx, base::move(owned_key), base::move(value))->second;
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) {
            data_[i].second = base::move(value);
            return data_[i].second;
        }
    }
    String owned_key(key);
    return insert_at(size_, base::move(owned_key), base::move(value))->second;
}

bool JsonObject::erase(StrView key) noexcept {
    iterator it = find(key);
    if (it == end()) return false;
    const usize idx = static_cast<usize>(it - data_);
    base::destroy_at(data_ + idx);
    for (usize i = idx + 1; i < size_; ++i) {
        base::construct_at(data_ + i - 1, base::move(data_[i]));
        base::destroy_at(data_ + i);
    }
    --size_;
    return true;
}

void JsonObject::push_back(String key, Json value) {
    if (size_ == capacity()) {
        reallocate_to(grow_capacity(size_ + 1));
    }
    base::construct_at(data_ + size_, value_type{base::move(key), base::move(value)});
    ++size_;
    cap_and_flags_ &= kCapMask;
}

void JsonObject::deduplicate() {
    if (size_ <= 1 || is_sorted()) return;
    if (size_ <= 16) {
        usize write = 0;
        for (usize read = 0; read < size_; ++read) {
            const StrView k = data_[read].first.view();
            usize existing = write;
            for (usize j = 0; j < write; ++j) {
                if (data_[j].first.view() == k) {
                    existing = j;
                    break;
                }
            }
            if (existing < write) {
                data_[existing].second = base::move(data_[read].second);
            } else {
                if (write != read) {
                    data_[write] = base::move(data_[read]);
                }
                ++write;
            }
        }
        if (write < size_) {
            base::destroy_n(data_ + write, size_ - write);
            size_ = write;
        }
        return;
    }
    if (size_ < 0xFFFFFFFFu) {
        dedup_hash_impl<u32>(data_, size_);
    } else {
        dedup_hash_impl<usize>(data_, size_);
    }
}

void JsonObject::sort_keys() {
    if (size_ <= 1) {
        cap_and_flags_ |= kSortedFlag;
        return;
    }
    // Single-pass fast path: already strictly sorted and unique needs zero work and zero allocation.
    bool strictly_sorted = true;
    for (usize i = 1; i < size_; ++i) {
        if (!(data_[i - 1].first.view() < data_[i].first.view())) {
            strictly_sorted = false;
            break;
        }
    }
    if (strictly_sorted) {
        cap_and_flags_ |= kSortedFlag;
        return;
    }

    if (size_ <= 16) {
        base::insertion_sort(data_, data_ + size_,
                             [](const value_type &a, const value_type &b) noexcept { return a.first.view() < b.first.view(); });
        usize write = 0;
        for (usize read = 0; read < size_; ++read) {
            if (read + 1 < size_ && data_[read].first == data_[read + 1].first) {
                continue;
            }
            if (write != read) {
                data_[write] = base::move(data_[read]);
            }
            ++write;
        }
        if (write < size_) {
            base::destroy_n(data_ + write, size_ - write);
            size_ = write;
        }
        cap_and_flags_ |= kSortedFlag;
        return;
    }

    if (size_ <= 0xFFFFFFFFu) {
        sort_keys_indexed_impl<u32>(data_, size_, cap_and_flags_, kSortedFlag, kCapMask);
    } else {
        sort_keys_indexed_impl<usize>(data_, size_, cap_and_flags_, kSortedFlag, kCapMask);
    }
}

bool operator==(const JsonObject &lhs, const JsonObject &rhs) noexcept { return objects_equal(lhs, rhs, false); }

bool json_equal(const Json &a, const Json &b, bool order_sensitive_objects) noexcept {
    if (a.is_number() && b.is_number()) {
        const JsonKind ka = a.kind_;
        const JsonKind kb = b.kind_;
        if (ka == kb) {
            if (ka == JsonKind::Int) return a.storage_.i == b.storage_.i;
            if (ka == JsonKind::Uint) return a.storage_.u == b.storage_.u;
            return a.storage_.d == b.storage_.d;
        }
        if (ka == JsonKind::Int && kb == JsonKind::Uint) {
            const i64 iv = a.storage_.i;
            return iv >= 0 && static_cast<u64>(iv) == b.storage_.u;
        }
        if (ka == JsonKind::Uint && kb == JsonKind::Int) {
            const i64 iv = b.storage_.i;
            return iv >= 0 && static_cast<u64>(iv) == a.storage_.u;
        }
        if (ka == JsonKind::Int && kb == JsonKind::Double) return eq_i64_f64(a.storage_.i, b.storage_.d);
        if (ka == JsonKind::Double && kb == JsonKind::Int) return eq_i64_f64(b.storage_.i, a.storage_.d);
        if (ka == JsonKind::Uint && kb == JsonKind::Double) return eq_u64_f64(a.storage_.u, b.storage_.d);
        return eq_u64_f64(b.storage_.u, a.storage_.d);
    }
    if (a.kind_ != b.kind_) return false;
    switch (a.kind_) {
        case JsonKind::Null: return true;
        case JsonKind::Bool: return a.storage_.b == b.storage_.b;
        case JsonKind::String: return a.storage_.s.view() == b.storage_.s.view();
        case JsonKind::Array: {
            const JsonArray &aa = a.storage_.arr;
            const JsonArray &ba = b.storage_.arr;
            if (aa.size() != ba.size()) return false;
            for (usize i = 0; i < aa.size(); ++i) {
                if (!json_equal(aa[i], ba[i], order_sensitive_objects)) return false;
            }
            return true;
        }
        case JsonKind::Object: return objects_equal(a.storage_.obj, b.storage_.obj, order_sensitive_objects);
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: base::unreachable();
    }
    return false;
}

// --- JsonReader ---

JsonReader::JsonReader(StrView input, JsonReadOptions opts) noexcept : input_(input), opts_(opts) {
    if (opts_.allow_bom && input_.size() >= 3 && static_cast<u8>(input_[0]) == 0xEFu && static_cast<u8>(input_[1]) == 0xBBu &&
        static_cast<u8>(input_[2]) == 0xBFu) {
        pos_ = 3;
    }
}

void JsonReader::skip_ws() noexcept {
    const char *const p = input_.data();
    const usize n = input_.size();
    usize i = pos_;
    if (i >= n || !is_ws(p[i])) return;
    ++i;
    while (i < n) {
        if (i + 8 <= n && load_u64_unaligned(p + i) == kRepeatSpace) {
            i += 8;
            continue;
        }
        if (!is_ws(p[i])) break;
        ++i;
    }
    pos_ = i;
}

bool JsonReader::expect_eof() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ < input_.size()) {
        fail_here(JsonErrorCode::TrailingContent, "unexpected trailing content");
        return false;
    }
    return true;
}

JsonToken JsonReader::peek() noexcept {
    if (has_error()) return JsonToken::Invalid;
    skip_ws();
    if (pos_ >= input_.size()) return JsonToken::Eof;
    const char c = input_[pos_];
    if (c == 'n') return JsonToken::Null;
    if (c == 't' || c == 'f') return JsonToken::Bool;
    if (c == '-' || is_digit(c)) return JsonToken::Number;
    if (c == '"') return JsonToken::String;
    if (c == '[') return JsonToken::ArrayStart;
    if (c == '{') return JsonToken::ObjectStart;
    return JsonToken::Invalid;
}

bool JsonReader::match_literal(StrView lit, JsonErrorCode wrong_start, StrView expected_msg) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, expected_msg);
        return false;
    }
    if (input_[pos_] != lit[0]) {
        fail_here(wrong_start, expected_msg);
        return false;
    }
    for (usize i = 1; i < lit.size(); ++i) {
        if (pos_ + i >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, input_.size(), "truncated literal");
            return false;
        }
        if (input_[pos_ + i] != lit[i]) {
            fail(JsonErrorCode::InvalidSyntax, pos_, "invalid literal");
            return false;
        }
    }
    pos_ += lit.size();
    return true;
}

bool JsonReader::read_null() noexcept { return match_literal("null", JsonErrorCode::ExpectedNull, "expected null"); }

bool JsonReader::read_bool(bool &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected boolean");
        return false;
    }
    if (input_[pos_] == 't') {
        if (!match_literal("true", JsonErrorCode::ExpectedBool, "expected boolean")) return false;
        out = true;
        return true;
    }
    if (input_[pos_] == 'f') {
        if (!match_literal("false", JsonErrorCode::ExpectedBool, "expected boolean")) return false;
        out = false;
        return true;
    }
    fail_here(JsonErrorCode::ExpectedBool, "expected boolean");
    return false;
}

bool JsonReader::scan_number_fast(ParsedNumber &num, JsonErrorCode wrong_start) noexcept {
    if (has_error()) return false;
    skip_ws();
    const char *const p = input_.data();
    const usize n = input_.size();
    usize i = pos_;
    if (i >= n) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected number");
        return false;
    }
    const usize start = i;
    const char first = p[i];
    if (first == '"' || first == 't' || first == 'f' || first == 'n' || first == '[' || first == '{') {
        fail(wrong_start, start, "expected number");
        return false;
    }
    if (first != '-' && !is_digit(first)) {
        fail(JsonErrorCode::InvalidNumber, start, "invalid number");
        return false;
    }

    bool has_minus = false;
    if (first == '-') {
        has_minus = true;
        ++i;
        if (i >= n || !is_digit(p[i])) {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "expected digit after '-'");
            return false;
        }
    }

    u64 mag = 0;
    bool mag_overflow = false;
    if (p[i] == '0') {
        ++i;
        if (i < n && is_digit(p[i])) {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "leading zero in number");
            return false;
        }
    } else {
        constexpr u64 kMaxDiv10 = 1844674407370955161ULL; // UINT64_MAX / 10
        constexpr u64 kMaxMod10 = 5ULL;                   // UINT64_MAX % 10
        while (i < n && is_digit(p[i])) {
            const u64 d = static_cast<u64>(p[i] - '0');
            if (!mag_overflow) {
                if (mag > kMaxDiv10 || (mag == kMaxDiv10 && d > kMaxMod10)) {
                    mag_overflow = true;
                } else {
                    mag = mag * 10ULL + d;
                }
            }
            ++i;
        }
    }

    bool has_frac = false;
    if (i < n && p[i] == '.') {
        has_frac = true;
        ++i;
        if (i >= n || !is_digit(p[i])) {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "expected digit after '.'");
            return false;
        }
        while (i < n && is_digit(p[i])) {
            ++i;
        }
    }

    bool has_exp = false;
    if (i < n && (p[i] == 'e' || p[i] == 'E')) {
        has_exp = true;
        ++i;
        if (i < n && (p[i] == '+' || p[i] == '-')) {
            ++i;
        }
        if (i >= n || !is_digit(p[i])) {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "expected digit in exponent");
            return false;
        }
        while (i < n && is_digit(p[i])) {
            ++i;
        }
    }

    if (i < n) {
        const char next = p[i];
        if (next == '.' || next == 'e' || next == 'E' || next == 'x' || next == 'X' || next == '_' || is_digit(next)) {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "malformed number");
            return false;
        }
    }

    pos_ = i;
    num.span = NumberSpan{start, i, has_minus, has_frac, has_exp};
    num.mag = mag;
    num.mag_overflow = mag_overflow;
    return true;
}

bool JsonReader::parse_f64_span(const NumberSpan &span, f64 &out) noexcept {
    const char *begin_p = input_.data() + span.start;
    const char *end_p = input_.data() + span.end;
    double val = 0.0;
    const std::from_chars_result res = std::from_chars(begin_p, end_p, val);
    if (res.ec == std::errc{} && res.ptr == end_p) {
        if (!std::isfinite(val)) {
            fail(JsonErrorCode::NumberOutOfRange, span.start, "floating-point overflow");
            return false;
        }
        out = val;
        return true;
    }
    if (res.ec == std::errc::result_out_of_range) {
        // Distinguish underflow to signed zero from overflow to +/-inf.
        const char *p = begin_p + (span.has_minus ? 1 : 0);
        const char *dot = nullptr;
        const char *exp_p = nullptr;
        const char *first_nz = nullptr;
        for (const char *q = p; q < end_p; ++q) {
            if (*q == '.') {
                dot = q;
            } else if (*q == 'e' || *q == 'E') {
                exp_p = q;
                break;
            } else if (!first_nz && *q != '0') {
                first_nz = q;
            }
        }
        if (!first_nz) {
            out = span.has_minus ? -0.0 : 0.0;
            return true;
        }
        const char *mantissa_end = exp_p ? exp_p : end_p;
        const char *int_end = dot ? dot : mantissa_end;
        const i64 digit_exp = (first_nz < int_end) ? static_cast<i64>(int_end - first_nz) - 1 : -static_cast<i64>(first_nz - dot);
        i64 exp_val = 0;
        if (exp_p) {
            const char *ep = exp_p + 1;
            bool exp_neg = false;
            if (ep < end_p && (*ep == '+' || *ep == '-')) {
                exp_neg = (*ep == '-');
                ++ep;
            }
            constexpr i64 kClamp = 1'000'000'000'000LL;
            while (ep < end_p) {
                if (exp_val < kClamp) {
                    exp_val = exp_val * 10 + static_cast<i64>(*ep - '0');
                }
                ++ep;
            }
            if (exp_neg) exp_val = -exp_val;
        }
        if (digit_exp + exp_val < 0) {
            out = span.has_minus ? -0.0 : 0.0;
            return true;
        }
        fail(JsonErrorCode::NumberOutOfRange, span.start, "floating-point overflow");
        return false;
    }
    fail(JsonErrorCode::InvalidNumber, span.start, "invalid floating-point number");
    return false;
}

bool JsonReader::read_i64(i64 &out) noexcept {
    ParsedNumber num{};
    if (!scan_number_fast(num, JsonErrorCode::ExpectedInt)) return false;
    if (num.span.has_frac || num.span.has_exp) {
        fail(JsonErrorCode::ExpectedInt, num.span.start, "expected integer");
        return false;
    }
    constexpr u64 kI64Max = 0x7FFFFFFFFFFFFFFFULL;
    constexpr u64 kI64MinMag = 0x8000000000000000ULL;
    if (num.mag_overflow || (num.span.has_minus ? (num.mag > kI64MinMag) : (num.mag > kI64Max))) {
        fail(JsonErrorCode::NumberOutOfRange, num.span.start, "integer out of i64 range");
        return false;
    }
    out = num.span.has_minus ? static_cast<i64>(0ULL - num.mag) : static_cast<i64>(num.mag);
    return true;
}

bool JsonReader::read_u64(u64 &out) noexcept {
    ParsedNumber num{};
    if (!scan_number_fast(num, JsonErrorCode::ExpectedInt)) return false;
    if (num.span.has_frac || num.span.has_exp) {
        fail(JsonErrorCode::ExpectedInt, num.span.start, "expected unsigned integer");
        return false;
    }
    if (num.span.has_minus) {
        fail(JsonErrorCode::NumberOutOfRange, num.span.start, "negative integer out of u64 range");
        return false;
    }
    if (num.mag_overflow) {
        fail(JsonErrorCode::NumberOutOfRange, num.span.start, "integer out of u64 range");
        return false;
    }
    out = num.mag;
    return true;
}

bool JsonReader::read_int(int &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    const usize start = pos_;
    i64 val = 0;
    if (!read_i64(val)) return false;
    if (val < static_cast<i64>(std::numeric_limits<int>::min()) || val > static_cast<i64>(std::numeric_limits<int>::max())) {
        fail(JsonErrorCode::NumberOutOfRange, start, "integer out of int range");
        return false;
    }
    out = static_cast<int>(val);
    return true;
}

bool JsonReader::read_f64(f64 &out) noexcept {
    ParsedNumber num{};
    if (!scan_number_fast(num, JsonErrorCode::ExpectedNumber)) return false;
    return parse_f64_span(num.span, out);
}

bool JsonReader::parse_hex4(usize esc_pos, u32 &out) noexcept {
    u32 cp = 0;
    for (usize i = 0; i < 4; ++i) {
        if (pos_ + i >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "truncated \\u escape");
            return false;
        }
        const int d = hex_digit_value(input_[pos_ + i]);
        if (d < 0) {
            fail(JsonErrorCode::InvalidEscape, esc_pos, "invalid hex digit in \\u escape");
            return false;
        }
        cp = (cp << 4) | static_cast<u32>(d);
    }
    pos_ += 4;
    out = cp;
    return true;
}

bool JsonReader::scan_string_chunk(usize quote_pos) noexcept {
    const char *const p = input_.data();
    const usize n = input_.size();
    for (;;) {
        while (pos_ + 8 <= n) {
            const u64 stop = swar_string_stop(load_u64_unaligned(p + pos_));
            if (stop != 0) {
                pos_ += static_cast<usize>(__builtin_ctzll(stop)) >> 3;
                break;
            }
            pos_ += 8;
        }
        while (pos_ < n) {
            const u8 c = static_cast<u8>(p[pos_]);
            if (c == '"' || c == '\\') return true;
            if (c < 0x20u) {
                fail(JsonErrorCode::InvalidString, pos_, "unescaped control character in string");
                return false;
            }
            if (c >= 0x80u) {
                if (opts_.validate_utf8) {
                    bool valid = false;
                    const usize step = utf8_step(input_, pos_, valid);
                    if (!valid) {
                        fail(JsonErrorCode::InvalidUtf8, pos_, "invalid UTF-8 in string");
                        return false;
                    }
                    pos_ += step;
                } else {
                    ++pos_;
                }
                if (pos_ + 8 <= n) {
                    const u8 next = static_cast<u8>(p[pos_]);
                    if (next >= 0x20u && next < 0x80u && next != '"' && next != '\\') break;
                }
                continue;
            }
            ++pos_;
        }
        if (pos_ >= n) {
            fail(JsonErrorCode::UnexpectedEof, quote_pos, "unterminated string");
            return false;
        }
    }
}

bool JsonReader::read_string(String &out) {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected string");
        return false;
    }
    if (input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected string");
        return false;
    }

    const usize quote_pos = pos_;
    ++pos_;
    const usize content_start = pos_;

    // Single-pass scan validates UTF-8 and control characters inline; escape-free strings copy once.
    if (!scan_string_chunk(quote_pos)) return false;
    if (input_[pos_] == '"') {
        out.assign(input_.data() + content_start, pos_ - content_start);
        ++pos_;
        return true;
    }

    // Slow path: decode escape sequences chunk by chunk.
    out.clear();
    usize chunk_start = content_start;

    for (;;) {
        if (pos_ > chunk_start) {
            out.append(input_.data() + chunk_start, pos_ - chunk_start);
        }

        if (input_[pos_] == '"') {
            ++pos_;
            return true;
        }

        const usize esc_pos = pos_;
        ++pos_;
        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "unterminated escape sequence");
            return false;
        }
        const char esc = input_[pos_++];
        switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                u32 cp = 0;
                if (!parse_hex4(esc_pos, cp)) return false;

                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired high surrogate");
                        return false;
                    }
                    const usize low_esc_pos = pos_;
                    pos_ += 2;
                    u32 low = 0;
                    if (!parse_hex4(low_esc_pos, low)) return false;
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "high surrogate not followed by low surrogate");
                        return false;
                    }
                    cp = 0x10000u + ((cp - 0xD800u) << 10) + (low - 0xDC00u);
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired low surrogate");
                    return false;
                }
                append_utf8_codepoint(out, cp);
                break;
            }
            default: fail(JsonErrorCode::InvalidEscape, esc_pos, "unknown escape sequence"); return false;
        }

        chunk_start = pos_;
        if (!scan_string_chunk(quote_pos)) return false;
    }
}

bool JsonReader::skip_string() noexcept {
    if (has_error()) return false;
    if (pos_ >= input_.size() || input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected string");
        return false;
    }
    const usize quote_pos = pos_;
    ++pos_;

    for (;;) {
        if (!scan_string_chunk(quote_pos)) return false;
        if (input_[pos_] == '"') {
            ++pos_;
            return true;
        }

        const usize esc_pos = pos_;
        ++pos_;
        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "unterminated escape sequence");
            return false;
        }
        const char esc = input_[pos_++];
        switch (esc) {
            case '"':
            case '\\':
            case '/':
            case 'b':
            case 'f':
            case 'n':
            case 'r':
            case 't': break;
            case 'u': {
                u32 cp = 0;
                if (!parse_hex4(esc_pos, cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired high surrogate");
                        return false;
                    }
                    const usize low_esc_pos = pos_;
                    pos_ += 2;
                    u32 low = 0;
                    if (!parse_hex4(low_esc_pos, low)) return false;
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "high surrogate not followed by low surrogate");
                        return false;
                    }
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired low surrogate");
                    return false;
                }
                break;
            }
            default: fail(JsonErrorCode::InvalidEscape, esc_pos, "unknown escape sequence"); return false;
        }
    }
}

bool JsonReader::begin_array() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected '['");
        return false;
    }
    if (input_[pos_] != '[') {
        fail_here(JsonErrorCode::ExpectedArray, "expected '['");
        return false;
    }
    if (depth_ >= opts_.max_depth) {
        fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
        return false;
    }
    ++depth_;
    ++pos_;
    return true;
}

bool JsonReader::next_array_elem(bool &first) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated array");
        return false;
    }
    if (input_[pos_] == ']') {
        ++pos_;
        if (depth_ > 0) --depth_;
        first = false;
        return false;
    }
    if (first) {
        if (input_[pos_] == ',') {
            fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
            return false;
        }
        first = false;
        return true;
    }
    if (input_[pos_] != ',') {
        fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or ']' in array");
        return false;
    }
    ++pos_;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated array after ','");
        return false;
    }
    if (input_[pos_] == ']') {
        fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in array");
        return false;
    }
    if (input_[pos_] == ',') {
        fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' in array");
        return false;
    }
    return true;
}

bool JsonReader::begin_object() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected '{'");
        return false;
    }
    if (input_[pos_] != '{') {
        fail_here(JsonErrorCode::ExpectedObject, "expected '{'");
        return false;
    }
    if (depth_ >= opts_.max_depth) {
        fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
        return false;
    }
    ++depth_;
    ++pos_;
    return true;
}

bool JsonReader::next_object_key(bool &first, String &key) {
    usize ignored_start = 0;
    return next_object_key_with_offset(first, key, ignored_start);
}

bool JsonReader::next_object_key_with_offset(bool &first, String &key, usize &key_start) {
    key_start = 0;
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated object");
        return false;
    }
    if (input_[pos_] == '}') {
        ++pos_;
        if (depth_ > 0) --depth_;
        first = false;
        return false;
    }
    if (first) {
        first = false;
    } else {
        if (input_[pos_] != ',') {
            fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or '}' in object");
            return false;
        }
        ++pos_;
        skip_ws();
        if (pos_ >= input_.size()) {
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated object after ','");
            return false;
        }
        if (input_[pos_] == '}') {
            fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in object");
            return false;
        }
    }
    if (input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected object key string");
        return false;
    }
    key_start = pos_ + 1;
    if (!read_string(key)) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
        return false;
    }
    if (input_[pos_] != ':') {
        fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
        return false;
    }
    ++pos_;
    return true;
}

bool JsonReader::skip_value() noexcept {
    if (has_error()) return false;
    // Frame byte: bit 0 = Object(1)/Array(0), bit 1 = has_elements.
    SmallVec<u8, 64> stack;
    bool expecting_value = true;
    for (;;) {
        if (expecting_value) {
            skip_ws();
            if (pos_ >= input_.size()) {
                fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
                return false;
            }
            const char c = input_[pos_];
            if (c == '[') {
                if (depth_ >= opts_.max_depth) {
                    fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                    return false;
                }
                ++depth_;
                ++pos_;
                stack.push_back(0x00u);
                expecting_value = false;
            } else if (c == '{') {
                if (depth_ >= opts_.max_depth) {
                    fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                    return false;
                }
                ++depth_;
                ++pos_;
                stack.push_back(0x01u);
                expecting_value = false;
            } else if (c == '"') {
                if (!skip_string()) return false;
                expecting_value = false;
            } else if (c == 'n') {
                if (!read_null()) return false;
                expecting_value = false;
            } else if (c == 't' || c == 'f') {
                bool ignored = false;
                if (!read_bool(ignored)) return false;
                expecting_value = false;
            } else if (c == '-' || is_digit(c)) {
                ParsedNumber num{};
                if (!scan_number_fast(num, JsonErrorCode::InvalidNumber)) return false;
                expecting_value = false;
            } else if (c == '+' || c == '.' || c == 'N' || c == 'I') {
                fail_here(JsonErrorCode::InvalidNumber, "invalid number");
                return false;
            } else {
                fail_here(JsonErrorCode::UnexpectedChar, "unexpected character while parsing value");
                return false;
            }
        }

        if (stack.empty()) return true;

        skip_ws();
        if (pos_ >= input_.size()) {
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated container");
            return false;
        }
        u8 &top = stack.back();
        const bool is_obj = (top & 0x01u) != 0;
        const bool is_first = (top & 0x02u) == 0;
        const char close = is_obj ? '}' : ']';

        if (input_[pos_] == close) {
            ++pos_;
            if (depth_ > 0) --depth_;
            stack.pop_back();
            continue;
        }
        if (!is_first) {
            if (input_[pos_] != ',') {
                fail_here(JsonErrorCode::UnexpectedChar, is_obj ? "expected ',' or '}' in object" : "expected ',' or ']' in array");
                return false;
            }
            ++pos_;
            skip_ws();
            if (pos_ >= input_.size()) {
                fail_here(JsonErrorCode::UnexpectedEof, "unterminated container after ','");
                return false;
            }
            if (input_[pos_] == close) {
                fail_here(JsonErrorCode::UnexpectedChar, is_obj ? "trailing comma in object" : "trailing comma in array");
                return false;
            }
        } else {
            if (!is_obj && input_[pos_] == ',') {
                fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
                return false;
            }
            top |= 0x02u;
        }
        if (is_obj) {
            if (input_[pos_] != '"') {
                fail_here(JsonErrorCode::ExpectedString, "expected object key string");
                return false;
            }
            if (!skip_string()) return false;
            skip_ws();
            if (pos_ >= input_.size()) {
                fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
                return false;
            }
            if (input_[pos_] != ':') {
                fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
                return false;
            }
            ++pos_;
        }
        expecting_value = true;
    }
}

bool JsonReader::read_raw_value(StrView &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    const usize start = pos_;
    if (!skip_value()) return false;
    out = StrView(input_.data() + start, pos_ - start);
    return true;
}

bool JsonReader::read_dom(Json &out) {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
        return false;
    }
    const char c = input_[pos_];
    if (c == 'n') {
        if (!read_null()) return false;
        out = Json(nullptr);
        return true;
    }
    if (c == 't' || c == 'f') {
        bool b = false;
        if (!read_bool(b)) return false;
        out = Json(b);
        return true;
    }
    if (c == '"') {
        String s;
        if (!read_string(s)) return false;
        out = Json(base::move(s));
        return true;
    }
    if (c == '-' || is_digit(c)) {
        ParsedNumber num{};
        if (!scan_number_fast(num, JsonErrorCode::InvalidNumber)) return false;
        if (!num.span.has_frac && !num.span.has_exp && !num.mag_overflow) {
            constexpr u64 kI64Max = 0x7FFFFFFFFFFFFFFFULL;
            constexpr u64 kI64MinMag = 0x8000000000000000ULL;
            if (num.span.has_minus) {
                if (num.mag <= kI64MinMag) {
                    out = Json(static_cast<i64>(0ULL - num.mag));
                    return true;
                }
            } else {
                if (num.mag <= kI64Max) {
                    out = Json(static_cast<i64>(num.mag));
                    return true;
                }
                out = Json(num.mag);
                return true;
            }
        }
        f64 dv = 0.0;
        if (!parse_f64_span(num.span, dv)) return false;
        out = Json(dv);
        return true;
    }
    if (c == '[') {
        if (!begin_array()) return false;
        JsonArray arr;
        bool first = true;
        while (next_array_elem(first)) {
            Json elem;
            if (!read_dom(elem)) return false;
            arr.push_back(base::move(elem));
        }
        if (has_error()) return false;
        out = Json(base::move(arr));
        return true;
    }
    if (c == '{') {
        if (!begin_object()) return false;
        JsonObject obj;
        String key;
        bool first = true;
        while (next_object_key(first, key)) {
            Json val;
            if (!read_dom(val)) return false;
            obj.push_back(base::move(key), base::move(val));
        }
        if (has_error()) return false;
        if (opts_.sort_keys) {
            obj.sort_keys();
        } else {
            obj.deduplicate();
        }
        out = Json(base::move(obj));
        return true;
    }
    if (c == '+' || c == '.' || c == 'N' || c == 'I') {
        fail_here(JsonErrorCode::InvalidNumber, "invalid number");
        return false;
    }
    fail_here(JsonErrorCode::UnexpectedChar, "unexpected character while parsing value");
    return false;
}

// --- JsonWriter ---

void JsonWriter::write_indent(usize depth) {
    if (opts_.indent > 0 && depth > 0) {
        out_->append(depth * static_cast<usize>(opts_.indent), ' ');
    }
}

void JsonWriter::before_value() {
    if (stack_.empty()) return;
    if ((stack_.back() & 0x01u) != 0) {
        detail::debug_assert(after_key_);
    }
    if (after_key_) {
        after_key_ = false;
        return;
    }
    u8 &top = stack_.back();
    if ((top & 0x02u) != 0) {
        out_->push_back(',');
        if (opts_.indent >= 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    } else {
        top |= 0x02u;
        if (opts_.indent >= 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    }
}

void JsonWriter::write_escaped_string(StrView s) {
    const char *const p = s.data();
    const usize n = s.size();
    const bool esc_slash = opts_.escape_slash;
    const bool esc_del = opts_.escape_del;
    const bool repair = opts_.repair_invalid_utf8;

    out_->push_back('"');
    usize chunk_start = 0;
    usize i = 0;
    while (i < n) {
        while (i + 8 <= n) {
            const u64 w = load_u64_unaligned(p + i);
            u64 stop = swar_string_stop(w);
            if (esc_slash) stop |= swar_has_byte(w, kRepeatSlash);
            if (esc_del) stop |= swar_has_byte(w, kRepeatDel);
            if (stop != 0) {
                i += static_cast<usize>(__builtin_ctzll(stop)) >> 3;
                break;
            }
            i += 8;
        }
        if (i >= n) break;

        const u8 c = static_cast<u8>(p[i]);
        if (c >= 0x20u && c < 0x80u && c != '"' && c != '\\' && (c != '/' || !esc_slash) && (c != 0x7Fu || !esc_del)) {
            ++i;
            continue;
        }
        if (c >= 0x80u) {
            if (!repair) {
                ++i;
                continue;
            }
            bool valid = false;
            const usize step = utf8_step(s, i, valid);
            if (valid) {
                i += step;
                continue;
            }
            if (i > chunk_start) {
                out_->append(p + chunk_start, i - chunk_start);
            }
            out_->append(kUtf8Replacement);
            i += step;
            chunk_start = i;
            continue;
        }
        if (i > chunk_start) {
            out_->append(p + chunk_start, i - chunk_start);
        }
        switch (c) {
            case '"': out_->append("\\\"", 2); break;
            case '\\': out_->append("\\\\", 2); break;
            case '/': out_->append("\\/", 2); break;
            case '\b': out_->append("\\b", 2); break;
            case '\f': out_->append("\\f", 2); break;
            case '\n': out_->append("\\n", 2); break;
            case '\r': out_->append("\\r", 2); break;
            case '\t': out_->append("\\t", 2); break;
            case 0x7Fu: out_->append("\\u007f", 6); break;
            default: {
                char esc[6] = {'\\', 'u', '0', '0', kLowerHex[c >> 4], kLowerHex[c & 0x0Fu]};
                out_->append(esc, 6);
                break;
            }
        }
        ++i;
        chunk_start = i;
    }
    if (n > chunk_start) {
        out_->append(p + chunk_start, n - chunk_start);
    }
    out_->push_back('"');
}

void JsonWriter::write_null() {
    before_value();
    out_->append("null", 4);
}

void JsonWriter::write_bool(bool v) {
    before_value();
    if (v) {
        out_->append("true", 4);
    } else {
        out_->append("false", 5);
    }
}

void JsonWriter::write_i64(i64 v) {
    before_value();
    append_decimal_i64(*out_, v);
}

void JsonWriter::write_u64(u64 v) {
    before_value();
    append_decimal_u64(*out_, v);
}

void JsonWriter::write_int(int v) { write_i64(static_cast<i64>(v)); }

void JsonWriter::write_f64(f64 v) {
    before_value();
    if (!std::isfinite(v)) {
        out_->append("null", 4);
        return;
    }
    char buf[64];
    const std::to_chars_result res = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::general);
    if (res.ec != std::errc{}) {
        out_->append("null", 4);
        return;
    }
    out_->append(buf, static_cast<usize>(res.ptr - buf));
}

void JsonWriter::write_string(StrView s) {
    String copy;
    if (view_aliases_string(s, out_->str())) {
        copy = String(s);
        s = copy.view();
    }
    before_value();
    write_escaped_string(s);
}

void JsonWriter::write_raw(StrView raw_json) {
    String copy;
    if (view_aliases_string(raw_json, out_->str())) {
        copy = String(raw_json);
        raw_json = copy.view();
    }
    before_value();
    out_->append(raw_json);
}

void JsonWriter::begin_array() {
    before_value();
    out_->push_back('[');
    stack_.push_back(0x00u);
}

void JsonWriter::end_array() {
    detail::debug_assert(!stack_.empty() && (stack_.back() & 0x01u) == 0);
    if (!stack_.empty()) {
        const u8 top = stack_.back();
        stack_.pop_back();
        if (opts_.indent >= 0 && (top & 0x02u) != 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    }
    out_->push_back(']');
}

void JsonWriter::begin_object() {
    before_value();
    out_->push_back('{');
    stack_.push_back(0x01u);
}

void JsonWriter::key(StrView k) {
    detail::debug_assert(!stack_.empty() && (stack_.back() & 0x01u) != 0 && !after_key_);
    String copy;
    if (view_aliases_string(k, out_->str())) {
        copy = String(k);
        k = copy.view();
    }
    if (!stack_.empty()) {
        u8 &top = stack_.back();
        if ((top & 0x02u) != 0) {
            out_->push_back(',');
            if (opts_.indent >= 0) {
                out_->push_back('\n');
                write_indent(stack_.size());
            }
        } else {
            top |= 0x02u;
            if (opts_.indent >= 0) {
                out_->push_back('\n');
                write_indent(stack_.size());
            }
        }
    }
    write_escaped_string(k);
    out_->push_back(':');
    if (opts_.indent >= 0) {
        out_->push_back(' ');
    }
    after_key_ = true;
}

void JsonWriter::end_object() {
    detail::debug_assert(!stack_.empty() && (stack_.back() & 0x01u) != 0 && !after_key_);
    after_key_ = false;
    if (!stack_.empty()) {
        const u8 top = stack_.back();
        stack_.pop_back();
        if (opts_.indent >= 0 && (top & 0x02u) != 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    }
    out_->push_back('}');
}

void JsonWriter::write_dom(const Json &value) {
    switch (value.kind_) {
        case JsonKind::Null: write_null(); break;
        case JsonKind::Bool: write_bool(value.storage_.b); break;
        case JsonKind::Int: write_i64(value.storage_.i); break;
        case JsonKind::Uint: write_u64(value.storage_.u); break;
        case JsonKind::Double: write_f64(value.storage_.d); break;
        case JsonKind::String: write_string(value.storage_.s.view()); break;
        case JsonKind::Array: {
            begin_array();
            for (const Json &elem : value.storage_.arr) {
                write_dom(elem);
            }
            end_array();
            break;
        }
        case JsonKind::Object: {
            begin_object();
            const JsonObject &obj = value.storage_.obj;
            if (opts_.sort_keys && !obj.is_sorted() && obj.size() > 1) {
                const auto *entries = obj.data();
                SmallVec<usize, 16> order;
                order.reserve(obj.size());
                for (usize i = 0; i < obj.size(); ++i) {
                    order.push_back(i);
                }
                base::sort(order.begin(), order.end(), [entries](usize a, usize b) noexcept {
                    const int cmp = entries[a].first.view().compare(entries[b].first.view());
                    return cmp != 0 ? (cmp < 0) : (a < b);
                });
                for (usize idx : order) {
                    key(entries[idx].first.view());
                    write_dom(entries[idx].second);
                }
            } else {
                for (const auto &[k, v] : obj) {
                    key(k.view());
                    write_dom(v);
                }
            }
            end_object();
            break;
        }
    }
}

// --- Free helpers ---

Expected<Json, JsonError> parse_json(StrView input, JsonReadOptions opts) {
    JsonReader reader(input, opts);
    Json value;
    if (!reader.read_dom(value) || !reader.expect_eof()) {
        return Unexpected(reader.error());
    }
    return value;
}

String dump_json(const Json &value, JsonWriteOptions opts) {
    JsonWriter writer(opts);
    writer.write_dom(value);
    return writer.take();
}

// --- Table-driven reflection runtime ---

namespace detail {

namespace {

void populate_from_reader(const JsonReader &r, JsonDecodeError &err) {
    const JsonError &re = r.error();
    if (re) {
        err.code = re.code;
        err.offset = re.offset;
        err.detail.assign(re.detail);
    } else {
        err.code = JsonErrorCode::InvalidSyntax;
        err.offset = r.offset();
        err.detail.assign("invalid JSON");
    }
}

bool is_ignored_key(Span<const StrView> ignored_keys, StrView key) noexcept {
    for (StrView ig : ignored_keys) {
        if (ig == key) return true;
    }
    return false;
}

usize find_field_with_hint(Span<const JsonFieldDesc> fields, StrView key, usize &hint) noexcept {
    const usize n = fields.size();
    if (n == 0) return 0;
    for (usize step = 0; step < n; ++step) {
        const usize idx = (hint + step < n) ? (hint + step) : (hint + step - n);
        const JsonFieldDesc &f = fields[idx];
        if ((f.flags & kFieldSkip) == 0 && f.name == key) {
            hint = (idx + 1 < n) ? (idx + 1) : 0;
            return idx;
        }
    }
    return n;
}

} // namespace

bool decode_object_text(JsonReader &r, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err) {
    if (r.has_error()) {
        populate_from_reader(r, err);
        return false;
    }
    r.skip_ws();
    const usize obj_start = r.offset();
    if (!r.begin_object()) {
        populate_from_reader(r, err);
        return false;
    }

    const usize n = desc.fields.size();
    u64 seen_inline = 0;
    SmallVec<u64, 4> seen_words;
    if (n > 64) {
        seen_words.resize((n + 63) / 64, 0);
    }
    auto is_seen = [&](usize idx) noexcept -> bool {
        if (n <= 64) return (seen_inline & (u64{1} << idx)) != 0;
        return (seen_words[idx >> 6] & (u64{1} << (idx & 63))) != 0;
    };
    auto mark_seen = [&](usize idx) noexcept {
        if (n <= 64) {
            seen_inline |= (u64{1} << idx);
        } else {
            seen_words[idx >> 6] |= (u64{1} << (idx & 63));
        }
    };

    usize hint = 0;
    String key;
    bool first = true;
    usize key_start = 0;
    while (r.next_object_key_with_offset(first, key, key_start)) {
        const usize found = find_field_with_hint(desc.fields, key.view(), hint);
        if (found == n) {
            if (desc.allow_unknown || is_ignored_key(desc.ignored_keys, key.view())) {
                if (!r.skip_value()) {
                    populate_from_reader(r, err);
                    err.prepend_field(key.view());
                    return false;
                }
                continue;
            }
            err.code = JsonErrorCode::UnknownKey;
            err.offset = key_start;
            err.detail.assign("unknown key");
            err.prepend_field(key.view());
            return false;
        }

        const JsonFieldDesc &f = desc.fields[found];
        if (is_seen(found) && !desc.allow_duplicate) {
            err.code = JsonErrorCode::DuplicateKey;
            err.offset = key_start;
            err.detail.assign("duplicate key");
            err.prepend_field(f.name);
            return false;
        }
        mark_seen(found);

        if ((f.flags & kFieldConstTag) != 0) {
            r.skip_ws();
            const usize val_start = r.offset();
            String actual;
            if (!r.read_string(actual)) {
                populate_from_reader(r, err);
                err.prepend_field(f.name);
                return false;
            }
            if (actual.view() != f.const_value) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = val_start;
                err.detail.assign("constant tag mismatch");
                err.prepend_field(f.name);
                return false;
            }
            continue;
        }

        if (!f.read_text(r, obj, err)) {
            if (!err) populate_from_reader(r, err);
            err.prepend_field(f.name);
            return false;
        }
    }

    if (r.has_error()) {
        populate_from_reader(r, err);
        return false;
    }

    for (usize i = 0; i < n; ++i) {
        const JsonFieldDesc &f = desc.fields[i];
        if ((f.flags & kFieldSkip) == 0 && (f.flags & kFieldRequired) != 0 && !is_seen(i)) {
            err.code = JsonErrorCode::MissingKey;
            err.offset = obj_start;
            err.detail.assign("missing required key");
            err.prepend_field(f.name);
            return false;
        }
    }

    if (desc.validate && !desc.validate(obj, err)) {
        if (!err) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = obj_start;
            err.detail.assign("validation failed");
        } else if (err.offset == 0) {
            err.offset = obj_start;
        }
        return false;
    }

    return true;
}

bool decode_object_dom(JsonRef ref, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err) {
    if (!ref.is_object()) {
        err.code = JsonErrorCode::ExpectedObject;
        err.offset = 0;
        err.detail.assign("expected JSON object");
        return false;
    }

    const usize n = desc.fields.size();
    u64 seen_inline = 0;
    SmallVec<u64, 4> seen_words;
    if (n > 64) {
        seen_words.resize((n + 63) / 64, 0);
    }
    auto is_seen = [&](usize idx) noexcept -> bool {
        if (n <= 64) return (seen_inline & (u64{1} << idx)) != 0;
        return (seen_words[idx >> 6] & (u64{1} << (idx & 63))) != 0;
    };
    auto mark_seen = [&](usize idx) noexcept {
        if (n <= 64) {
            seen_inline |= (u64{1} << idx);
        } else {
            seen_words[idx >> 6] |= (u64{1} << (idx & 63));
        }
    };

    usize hint = 0;
    for (const auto &[k, v] : ref.members()) {
        const usize found = find_field_with_hint(desc.fields, k.view(), hint);
        if (found == n) {
            if (desc.allow_unknown || is_ignored_key(desc.ignored_keys, k.view())) {
                continue;
            }
            err.code = JsonErrorCode::UnknownKey;
            err.offset = 0;
            err.detail.assign("unknown key");
            err.prepend_field(k.view());
            return false;
        }

        const JsonFieldDesc &f = desc.fields[found];
        if (is_seen(found) && !desc.allow_duplicate) {
            err.code = JsonErrorCode::DuplicateKey;
            err.offset = 0;
            err.detail.assign("duplicate key");
            err.prepend_field(f.name);
            return false;
        }
        mark_seen(found);

        if ((f.flags & kFieldConstTag) != 0) {
            const Optional<StrView> actual = v.try_str();
            if (!actual) {
                err.code = JsonErrorCode::ExpectedString;
                err.offset = 0;
                err.detail.assign("expected string");
                err.prepend_field(f.name);
                return false;
            }
            if (*actual != f.const_value) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = 0;
                err.detail.assign("constant tag mismatch");
                err.prepend_field(f.name);
                return false;
            }
            continue;
        }

        if (!f.read_dom(JsonRef(v), obj, err)) {
            if (!err) {
                err.code = JsonErrorCode::InvalidSyntax;
                err.offset = 0;
                err.detail.assign("field decode failed");
            }
            err.prepend_field(f.name);
            return false;
        }
    }

    for (usize i = 0; i < n; ++i) {
        const JsonFieldDesc &f = desc.fields[i];
        if ((f.flags & kFieldSkip) == 0 && (f.flags & kFieldRequired) != 0 && !is_seen(i)) {
            err.code = JsonErrorCode::MissingKey;
            err.offset = 0;
            err.detail.assign("missing required key");
            err.prepend_field(f.name);
            return false;
        }
    }

    if (desc.validate && !desc.validate(obj, err)) {
        if (!err) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = 0;
            err.detail.assign("validation failed");
        }
        return false;
    }

    return true;
}

void encode_object(JsonWriter &w, const JsonObjectDesc &desc, const void *obj) {
    w.begin_object();
    const usize n = desc.fields.size();
    auto emit_field = [&](const JsonFieldDesc &f) {
        if ((f.flags & kFieldSkip) != 0) return;
        if ((f.flags & kFieldConstTag) != 0) {
            w.key(f.name);
            w.write_string(f.const_value);
            return;
        }
        if ((f.flags & (kFieldOptional | kFieldNullable)) != 0) {
            if (f.is_present && !f.is_present(obj)) {
                if ((f.flags & kFieldOptional) != 0 && (f.flags & kFieldEmitNull) != 0) {
                    w.key(f.name);
                    w.write_null();
                }
                return;
            }
        }
        w.key(f.name);
        f.write(w, obj);
    };

    if ((desc.sort_output || w.options().sort_keys) && n > 1) {
        SmallVec<usize, 32> order;
        order.reserve(n);
        for (usize i = 0; i < n; ++i) {
            order.push_back(i);
        }
        base::sort(order.begin(), order.end(), [&](usize a, usize b) noexcept {
            const int cmp = desc.fields[a].name.compare(desc.fields[b].name);
            return cmp != 0 ? (cmp < 0) : (a < b);
        });
        for (usize idx : order) {
            emit_field(desc.fields[idx]);
        }
    } else {
        for (usize i = 0; i < n; ++i) {
            emit_field(desc.fields[i]);
        }
    }
    w.end_object();
}

bool decode_tagged_text(JsonReader &r, StrView tag_key, Span<const StrView> tags, Optional<usize> default_idx,
                        bool (*decode_alt)(usize idx, JsonReader &sub, void *var, JsonDecodeError &err), void *var, JsonDecodeError &err,
                        bool allow_duplicate) {
    if (r.has_error()) {
        populate_from_reader(r, err);
        return false;
    }
    r.skip_ws();
    const usize obj_start = r.offset();
    if (obj_start >= r.input().size()) {
        r.fail_here(JsonErrorCode::UnexpectedEof, "expected '{'");
        populate_from_reader(r, err);
        return false;
    }
    if (r.input()[obj_start] != '{') {
        r.fail_here(JsonErrorCode::ExpectedObject, "expected '{'");
        populate_from_reader(r, err);
        return false;
    }

    StrView raw;
    if (!r.read_raw_value(raw)) {
        populate_from_reader(r, err);
        return false;
    }

    JsonReadOptions sub_opts = r.options();
    sub_opts.allow_bom = false;
    JsonReader scan(raw, sub_opts);
    if (!scan.begin_object()) {
        populate_from_reader(scan, err);
        err.offset += obj_start;
        return false;
    }

    bool found_tag = false;
    bool tag_is_null = false;
    String tag_val;
    usize tag_val_offset = 0;
    String key;
    bool first = true;
    usize key_start = 0;
    while (scan.next_object_key_with_offset(first, key, key_start)) {
        if (key.view() == tag_key) {
            if (found_tag && !allow_duplicate) {
                err.code = JsonErrorCode::DuplicateKey;
                err.offset = obj_start + key_start;
                err.detail.assign("duplicate tag key");
                err.prepend_field(tag_key);
                return false;
            }
            scan.skip_ws();
            tag_val_offset = scan.offset();
            const JsonToken tok = scan.peek();
            if (tok == JsonToken::Null) {
                if (!scan.read_null()) {
                    populate_from_reader(scan, err);
                    err.offset += obj_start;
                    return false;
                }
                found_tag = true;
                tag_is_null = true;
                tag_val.clear();
            } else if (tok == JsonToken::String) {
                if (!scan.read_string(tag_val)) {
                    populate_from_reader(scan, err);
                    err.offset += obj_start;
                    return false;
                }
                found_tag = true;
                tag_is_null = false;
            } else {
                err.code = JsonErrorCode::ExpectedString;
                err.offset = obj_start + tag_val_offset;
                err.detail.assign("expected string tag value");
                err.prepend_field(tag_key);
                return false;
            }
            continue;
        }
        if (!scan.skip_value()) {
            populate_from_reader(scan, err);
            err.offset += obj_start;
            return false;
        }
    }
    if (scan.has_error()) {
        populate_from_reader(scan, err);
        err.offset += obj_start;
        return false;
    }

    usize alt_idx = tags.size();
    if (!found_tag || tag_is_null) {
        if (default_idx.has_value()) {
            alt_idx = *default_idx;
        } else {
            err.code = found_tag ? JsonErrorCode::ExpectedString : JsonErrorCode::MissingKey;
            err.offset = found_tag ? (obj_start + tag_val_offset) : obj_start;
            err.detail.assign(found_tag ? "expected string tag value" : "missing tag key");
            err.prepend_field(tag_key);
            return false;
        }
    } else {
        for (usize i = 0; i < tags.size(); ++i) {
            if (default_idx.has_value() && *default_idx == i && tags[i].empty()) continue;
            if (tags[i] == tag_val.view()) {
                alt_idx = i;
                break;
            }
        }
        if (alt_idx == tags.size()) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = obj_start + tag_val_offset;
            err.detail.assign("unknown tag value");
            err.prepend_field(tag_key);
            return false;
        }
    }

    JsonReader sub(raw, sub_opts);
    if (!decode_alt(alt_idx, sub, var, err)) {
        if (!err) populate_from_reader(sub, err);
        err.offset += obj_start;
        return false;
    }
    if (!sub.expect_eof()) {
        populate_from_reader(sub, err);
        err.offset += obj_start;
        return false;
    }
    return true;
}

bool decode_tagged_dom(JsonRef ref, StrView tag_key, Span<const StrView> tags, Optional<usize> default_idx,
                       bool (*decode_alt)(usize idx, JsonRef sub, void *var, JsonDecodeError &err), void *var, JsonDecodeError &err,
                       bool allow_duplicate) {
    if (!ref.is_object()) {
        err.code = JsonErrorCode::ExpectedObject;
        err.offset = 0;
        err.detail.assign("expected JSON object");
        return false;
    }

    bool found_tag = false;
    bool tag_is_null = false;
    StrView tag_val{};
    for (const auto &[k, v] : ref.members()) {
        if (k.view() != tag_key) continue;
        if (found_tag && !allow_duplicate) {
            err.code = JsonErrorCode::DuplicateKey;
            err.offset = 0;
            err.detail.assign("duplicate tag key");
            err.prepend_field(tag_key);
            return false;
        }
        if (v.is_null()) {
            found_tag = true;
            tag_is_null = true;
            tag_val = {};
        } else if (const Optional<StrView> tv = v.try_str()) {
            found_tag = true;
            tag_is_null = false;
            tag_val = *tv;
        } else {
            err.code = JsonErrorCode::ExpectedString;
            err.offset = 0;
            err.detail.assign("expected string tag value");
            err.prepend_field(tag_key);
            return false;
        }
    }

    usize alt_idx = tags.size();
    if (!found_tag || tag_is_null) {
        if (default_idx.has_value()) {
            alt_idx = *default_idx;
        } else {
            err.code = found_tag ? JsonErrorCode::ExpectedString : JsonErrorCode::MissingKey;
            err.offset = 0;
            err.detail.assign(found_tag ? "expected string tag value" : "missing tag key");
            err.prepend_field(tag_key);
            return false;
        }
    } else {
        for (usize i = 0; i < tags.size(); ++i) {
            if (default_idx.has_value() && *default_idx == i && tags[i].empty()) continue;
            if (tags[i] == tag_val) {
                alt_idx = i;
                break;
            }
        }
        if (alt_idx == tags.size()) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = 0;
            err.detail.assign("unknown tag value");
            err.prepend_field(tag_key);
            return false;
        }
    }

    if (!decode_alt(alt_idx, ref, var, err)) {
        if (!err) {
            err.code = JsonErrorCode::InvalidSyntax;
            err.offset = 0;
            err.detail.assign("tagged variant decode failed");
        }
        return false;
    }
    return true;
}

} // namespace detail

} // namespace base
