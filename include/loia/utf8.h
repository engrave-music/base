#pragma once

#include "loia/string.h"

namespace loia {
struct StrBuf;
} // namespace loia

namespace loia::utf8 {

struct Decoded {
    char32_t cp;
    u8 len;
    bool valid;
};

[[nodiscard]] constexpr bool is_scalar(char32_t cp) noexcept { return cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF); }

// An ill-formed maximal subpart consumes 1..3 bytes and yields U+FFFD.
// At or past the end the result is {0, 0, false}.
[[nodiscard]] constexpr Decoded decode_next(StrView s, usize byte_offset = 0) noexcept {
    if (byte_offset >= s.size()) return {};
    const char *p = s.data() + byte_offset;
    const u8 lead = static_cast<u8>(p[0]);
    if (lead < 0x80) return {lead, 1, true};
    if (lead < 0xC2 || lead > 0xF4) return {0xFFFD, 1, false};

    const usize available = s.size() - byte_offset;
    if (available < 2) return {0xFFFD, 1, false};
    const u8 second = static_cast<u8>(p[1]);
    // The exceptional second-byte bounds exclude overlongs, surrogates, and values above U+10FFFF.
    const u8 low = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
    const u8 high = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;
    if (second < low || second > high) return {0xFFFD, 1, false};

    const u8 width = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    char32_t cp = ((lead & (0x7Fu >> width)) << 6) | (second & 0x3Fu);
    for (u8 len = 2; len < width; ++len) {
        if (len >= available) return {0xFFFD, len, false};
        const u8 next = static_cast<u8>(p[len]);
        if ((next & 0xC0) != 0x80) return {0xFFFD, len, false};
        cp = (cp << 6) | (next & 0x3F);
    }
    return {cp, width, true};
}

// Decodes the last maximal subpart of the prefix ending at min(end_offset, s.size()).
// An empty prefix yields {0, 0, false}.
[[nodiscard]] Decoded decode_prev(StrView s, usize end_offset) noexcept;

// Returns the starting byte offset of the first ill-formed subpart, or nullopt.
[[nodiscard]] Optional<usize> find_invalid(StrView s) noexcept;
[[nodiscard]] bool is_valid(StrView s) noexcept;

// Writes 1..4 bytes. A non-scalar leaves out untouched and returns zero.
[[nodiscard]] constexpr u8 encode(char32_t cp, char out[4]) noexcept {
    if (!is_scalar(cp)) return 0;
    if (cp <= 0x7F) {
        out[0] = static_cast<char>(cp);
        return 1;
    }
    if (cp <= 0x7FF) {
        out[0] = static_cast<char>(0xC0 | (cp >> 6));
        out[1] = static_cast<char>(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp <= 0xFFFF) {
        out[0] = static_cast<char>(0xE0 | (cp >> 12));
        out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out[2] = static_cast<char>(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = static_cast<char>(0xF0 | (cp >> 18));
    out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[3] = static_cast<char>(0x80 | (cp & 0x3F));
    return 4;
}

// Both sinks append U+FFFD for a non-scalar.
void append(String &out, char32_t cp) noexcept;
void append(StrBuf &out, char32_t cp) noexcept;

[[nodiscard]] String replace_invalid(StrView s) noexcept;
[[nodiscard]] usize codepoint_count(StrView s) noexcept;
// Each maximal ill-formed subpart counts as one codepoint. Out-of-range indices map to s.size().
[[nodiscard]] usize byte_offset_for_codepoint(StrView s, usize cp_index) noexcept;

struct Codepoint {
    char32_t cp;
    usize pos;
    u8 len;
    bool valid;
};

// Borrows the bytes of s for the lifetime of iteration.
class Codepoints {
public:
    class Iterator {
    public:
        using value_type = Codepoint;
        using difference_type = isize;

        constexpr Iterator() noexcept = default;

        [[nodiscard]] constexpr Codepoint operator*() const noexcept { return {decoded_.cp, pos_, decoded_.len, decoded_.valid}; }

        constexpr Iterator &operator++() noexcept {
            pos_ += decoded_.len;
            decoded_ = decode_next(s_, pos_);
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            auto prev = *this;
            ++*this;
            return prev;
        }

        [[nodiscard]] constexpr bool operator==(const Iterator &other) const noexcept {
            return s_.data() == other.s_.data() && pos_ == other.pos_ && s_.size() == other.s_.size();
        }

    private:
        friend class Codepoints;

        constexpr Iterator(StrView s, usize pos) noexcept : s_(s), pos_(pos), decoded_(decode_next(s, pos)) {}

        StrView s_;
        usize pos_ = 0;
        Decoded decoded_{};
    };

    explicit constexpr Codepoints(StrView s) noexcept : s_(s) {}

    [[nodiscard]] constexpr Iterator begin() const noexcept { return Iterator(s_, 0); }

    [[nodiscard]] constexpr Iterator end() const noexcept { return Iterator(s_, s_.size()); }

private:
    StrView s_;
};

[[nodiscard]] constexpr Codepoints codepoints(StrView s) noexcept { return Codepoints(s); }

} // namespace loia::utf8
