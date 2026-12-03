#include "loia/utf8.h"

#include "loia/fmt.h"

namespace loia::utf8 {

Decoded decode_prev(StrView s, usize end_offset) noexcept {
    const StrView prefix = s.substr(0, end_offset);
    const usize end = prefix.size();
    if (end == 0) return {};
    usize start = end - 1;
    while (start > 0 && end - start < 4 && (static_cast<u8>(prefix[start]) & 0xC0) == 0x80) --start;
    const Decoded d = decode_next(prefix, start);
    if (d.len == end - start) return d;
    // The last byte was a continuation beyond the candidate lead's valid prefix.
    return {0xFFFD, 1, false};
}

Optional<usize> find_invalid(StrView s) noexcept {
    for (usize i = 0; i < s.size();) {
        while (s.size() - i >= sizeof(u64)) {
            u64 word;
            __builtin_memcpy(&word, s.data() + i, sizeof(word));
            const u64 high_bits = word & 0x8080808080808080ULL;
            if (high_bits != 0) {
                static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__);
                i += static_cast<usize>(__builtin_ctzll(high_bits)) >> 3;
                break;
            }
            i += sizeof(word);
        }
        if (i == s.size()) break;
        const Decoded d = decode_next(s, i);
        if (!d.valid) return i;
        i += d.len;
    }
    return nullopt;
}

bool is_valid(StrView s) noexcept { return !find_invalid(s); }

void append(String &out, char32_t cp) noexcept {
    char bytes[4];
    u8 len = encode(cp, bytes);
    if (len == 0) len = encode(0xFFFD, bytes);
    out.append(bytes, len);
}

void append(StrBuf &out, char32_t cp) noexcept { append(detail::StrBufAccess::buffer(out), cp); }

String replace_invalid(StrView s) noexcept {
    auto bad = find_invalid(s);
    if (!bad) return String(s);

    String out = String::with_capacity(s.size());
    do {
        out.append(s.substr(0, *bad));
        append(out, 0xFFFD);
        s = s.substr(*bad + decode_next(s, *bad).len);
        bad = find_invalid(s);
    } while (bad);
    out.append(s);
    return out;
}

usize codepoint_count(StrView s) noexcept {
    usize count = 0;
    for (usize i = 0; i < s.size(); i += decode_next(s, i).len) ++count;
    return count;
}

usize byte_offset_for_codepoint(StrView s, usize cp_index) noexcept {
    usize i = 0;
    for (usize count = 0; count < cp_index && i < s.size(); ++count) i += decode_next(s, i).len;
    return i;
}

} // namespace loia::utf8
