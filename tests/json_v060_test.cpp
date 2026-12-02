#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <base/json.h>
#include <base/json_reflect.h>
#include <base/vec.h>
#include <gtest/gtest.h>

namespace {

// Exact-size heap allocation with NO trailing NUL byte so ASan traps any 1-byte or SIMD over-read past end.
struct HeapSlice {
    std::unique_ptr<char[]> buf;
    base::usize len = 0;

    explicit HeapSlice(std::string_view sv) : buf(sv.empty() ? nullptr : std::make_unique<char[]>(sv.size())), len(sv.size()) {
        if (!sv.empty()) {
            std::memcpy(buf.get(), sv.data(), sv.size());
        }
    }

    [[nodiscard]] base::StrView view() const noexcept { return base::StrView(buf.get(), len); }
};

[[nodiscard]] inline base::u64 bits_of(double d) noexcept { return __builtin_bit_cast(base::u64, d); }

[[nodiscard]] inline base::StrView to_base_sv(std::string_view sv) noexcept { return base::StrView(sv.data(), sv.size()); }

[[nodiscard]] inline std::string_view to_std_sv(base::StrView sv) noexcept { return std::string_view(sv.data(), sv.size()); }

struct StrOnly {
    base::String v{};

    bool operator==(const StrOnly &) const = default;
};

struct I64Only {
    base::i64 v = 0;

    bool operator==(const I64Only &) const = default;
};

struct U64Only {
    base::u64 v = 0;

    bool operator==(const U64Only &) const = default;
};

struct F64Only {
    base::f64 v = 0.0;

    bool operator==(const F64Only &) const = default;
};

struct VecI32Doc {
    base::Vec<base::i32> arr{};

    bool operator==(const VecI32Doc &) const = default;
};

struct VecI64Doc {
    base::Vec<base::i64> arr{};

    bool operator==(const VecI64Doc &) const = default;
};

struct VecU64Doc {
    base::Vec<base::u64> arr{};

    bool operator==(const VecU64Doc &) const = default;
};

struct VecF64Doc {
    base::Vec<base::f64> arr{};

    bool operator==(const VecF64Doc &) const = default;
};

// MNX-like 10-struct schema for full byte-for-byte writer / reflect / DOM parity.
struct MnxPitch {
    base::String step{};
    int octave = 4;
    base::Optional<int> alter{};

    bool operator==(const MnxPitch &) const = default;
};

struct MnxMarkings {
    bool staccato = false;
    bool accent = false;
    bool tenuto = false;
    base::Optional<base::String> dynamic{};

    bool operator==(const MnxMarkings &) const = default;
};

struct MnxNote {
    base::String id{};
    MnxPitch pitch{};
    base::Optional<int> staff{};
    base::Optional<bool> tied{};
    base::Optional<MnxMarkings> markings{};

    bool operator==(const MnxNote &) const = default;
};

struct MnxDuration {
    base::String base{};
    int dots = 0;
    double ratio = 1.0;

    bool operator==(const MnxDuration &) const = default;
};

struct MnxEvent {
    base::String id{};
    MnxDuration duration{};
    base::Vec<MnxNote> notes{};
    base::Optional<int> staff{};
    base::Optional<base::String> voice{};

    bool operator==(const MnxEvent &) const = default;
};

struct MnxSequence {
    base::String voice{};
    int staff = 1;
    base::Vec<MnxEvent> content{};

    bool operator==(const MnxSequence &) const = default;
};

struct MnxMeasure {
    int number = 1;
    base::Optional<base::String> barline{};
    base::Vec<MnxSequence> sequences{};

    bool operator==(const MnxMeasure &) const = default;
};

struct MnxPart {
    base::String id{};
    base::String name{};
    base::Vec<MnxMeasure> measures{};

    bool operator==(const MnxPart &) const = default;
};

struct MnxGlobalInfo {
    base::String title{};
    int version = 1;
    double tempo = 120.0;

    bool operator==(const MnxGlobalInfo &) const = default;
};

struct MnxScore {
    MnxGlobalInfo global{};
    base::Vec<MnxPart> parts{};

    bool operator==(const MnxScore &) const = default;
};

[[nodiscard]] base::u64 scalar_parse_u64(std::string_view digits) {
    base::u64 val = 0;
    for (char c : digits) {
        val = val * 10ULL + static_cast<base::u64>(c - '0');
    }
    return val;
}

[[nodiscard]] double scalar_parse_f64(std::string_view text) {
    double val = 0.0;
    const auto res = std::from_chars(text.data(), text.data() + text.size(), val);
    EXPECT_EQ(res.ec, std::errc{}) << "from_chars failed on: " << text;
    EXPECT_EQ(res.ptr, text.data() + text.size()) << "from_chars trailing on: " << text;
    return val;
}

[[nodiscard]] std::string make_mixed_ws(base::usize len) {
    static constexpr char kWs[4] = {' ', '\t', '\n', '\r'};
    std::string out(len, ' ');
    for (base::usize i = 0; i < len; ++i) {
        out[i] = kWs[i & 3u];
    }
    return out;
}

[[nodiscard]] std::string expected_json_escaped(std::string_view raw, bool escape_slash, bool escape_del) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.push_back('"');
    for (unsigned char c : raw) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '/':
                if (escape_slash) {
                    out += "\\/";
                } else {
                    out.push_back('/');
                }
                break;
            case 0x7Fu:
                if (escape_del) {
                    out += "\\u007f";
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
            default:
                if (c < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[c >> 4]);
                    out.push_back(kHex[c & 0x0Fu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

// --- 1. AVX2 & SSE4.2 32-byte / 16-byte exact-size non-NUL heap-buffer boundary sweeps ---

TEST(JsonV060BoundaryTest, SkipWsExactNonNulSweep) {
    // Pure whitespace (spaces and mixed whitespace) of every length 0..96 to EOF.
    for (base::usize len = 0; len <= 96; ++len) {
        for (bool mixed : {false, true}) {
            const std::string ws = mixed ? make_mixed_ws(len) : std::string(len, ' ');
            const HeapSlice hs(ws);

            base::JsonReader r(hs.view());
            r.skip_ws();
            EXPECT_EQ(r.offset(), len) << "len=" << len << " mixed=" << mixed;
            EXPECT_TRUE(r.at_end()) << "len=" << len;
            EXPECT_TRUE(r.expect_eof()) << "len=" << len;
            EXPECT_FALSE(r.has_error()) << "len=" << len;

            base::JsonReader r_peek(hs.view());
            EXPECT_EQ(r_peek.peek(), base::JsonToken::Eof) << "len=" << len;
            EXPECT_EQ(r_peek.offset(), len) << "len=" << len;
        }
    }

    // Leading whitespace of length 0..96 before scalar/container tokens, plus trailing whitespace boundaries.
    const std::pair<std::string_view, base::JsonToken> targets[] = {
        {"true", base::JsonToken::Bool},     {"null", base::JsonToken::Null},        {"12345", base::JsonToken::Number},
        {"\"ok\"", base::JsonToken::String}, {"[1,2]", base::JsonToken::ArrayStart}, {"{}", base::JsonToken::ObjectStart},
    };
    for (base::usize lead = 0; lead <= 96; ++lead) {
        const std::string ws = (lead & 1u) ? make_mixed_ws(lead) : std::string(lead, ' ');
        for (const auto &[tok_str, tok_kind] : targets) {
            const HeapSlice hs(ws + std::string(tok_str));
            base::JsonReader r(hs.view());
            EXPECT_EQ(r.peek(), tok_kind) << "lead=" << lead << " tok=" << tok_str;
            EXPECT_EQ(r.offset(), lead) << "lead=" << lead << " tok=" << tok_str;
            EXPECT_TRUE(r.skip_value()) << "lead=" << lead << " tok=" << tok_str;
            EXPECT_TRUE(r.expect_eof()) << "lead=" << lead << " tok=" << tok_str;
        }
    }

    // Trailing whitespace of critical 16B/32B boundary lengths after a short value.
    for (base::usize trail : {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{16}, base::usize{17}, base::usize{31},
                              base::usize{32}, base::usize{33}, base::usize{47}, base::usize{48}, base::usize{49}, base::usize{63},
                              base::usize{64}, base::usize{65}, base::usize{95}, base::usize{96}}) {
        const HeapSlice hs(std::string("1") + make_mixed_ws(trail));
        const auto dom = base::parse_json(hs.view());
        ASSERT_TRUE(dom.has_value()) << "trail=" << trail;
        EXPECT_EQ(dom->i64_or(), 1);
    }

    // Non-JSON whitespace control bytes (<= 0x20 but not ' ', '\t', '\n', '\r') must terminate skip_ws at exact offset k.
    for (base::usize k = 0; k <= 96; ++k) {
        for (char bad_ws : {'\x00', '\x0B', '\x0C', '\x1F'}) {
            std::string buf(97, ' ');
            buf[k] = bad_ws;
            const HeapSlice hs(std::string_view(buf.data(), k + 1));
            base::JsonReader r(hs.view());
            r.skip_ws();
            EXPECT_EQ(r.offset(), k) << "k=" << k << " byte=" << static_cast<int>(static_cast<unsigned char>(bad_ws));
        }
    }

    // Internal container whitespace runs of length 0..96 around '[', ',', ':', ']'.
    for (base::usize ws_len : {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{16}, base::usize{17}, base::usize{31},
                               base::usize{32}, base::usize{33}, base::usize{47}, base::usize{48}, base::usize{49}, base::usize{63},
                               base::usize{64}, base::usize{65}, base::usize{95}, base::usize{96}}) {
        const std::string ws = make_mixed_ws(ws_len);
        const std::string doc = ws + "{" + ws + "\"k\"" + ws + ":" + ws + "[" + ws + "1" + ws + "," + ws + "2" + ws + "]" + ws + "}" + ws;
        const HeapSlice hs(doc);
        const auto dom = base::parse_json(hs.view());
        ASSERT_TRUE(dom.has_value()) << "ws_len=" << ws_len;
        EXPECT_EQ((*dom)["k"][0].i64_or(), 1);
        EXPECT_EQ((*dom)["k"][1].i64_or(), 2);
    }
}

TEST(JsonV060BoundaryTest, ReadStringAndDomExactNonNulSweep) {
    // 1. Unescaped ASCII strings across content lengths 0..96 (buffer lengths 2..98, covering all 16B/32B boundaries).
    for (base::usize slen = 0; slen <= 96; ++slen) {
        std::string payload(slen, 'a');
        for (base::usize i = 0; i < slen; ++i) {
            payload[i] = static_cast<char>('A' + (i % 26));
        }
        const std::string quoted = std::string("\"") + payload + "\"";
        const HeapSlice hs(quoted);

        // Fresh SSO destination String.
        {
            base::JsonReader r(hs.view());
            base::String out;
            ASSERT_TRUE(r.read_string(out)) << "slen=" << slen;
            EXPECT_TRUE(r.expect_eof()) << "slen=" << slen;
            EXPECT_EQ(to_std_sv(out.view()), payload);
        }
        // Pre-allocated heap destination String (bypasses is_short fast path).
        {
            base::JsonReader r(hs.view());
            base::String out = base::String::repeated('Z', 40);
            ASSERT_TRUE(r.read_string(out)) << "slen=" << slen;
            EXPECT_TRUE(r.expect_eof()) << "slen=" << slen;
            EXPECT_EQ(to_std_sv(out.view()), payload);
        }
        // DOM parse_json.
        {
            const auto dom = base::parse_json(hs.view());
            ASSERT_TRUE(dom.has_value()) << "slen=" << slen;
            EXPECT_EQ(to_std_sv(dom->str_or()), payload);
        }
        // Reflected StrOnly in {"v":"..."}.
        {
            const HeapSlice obj_hs(std::string("{\"v\":") + quoted + "}");
            const auto res = base::from_json<StrOnly>(obj_hs.view());
            ASSERT_TRUE(res.has_value()) << "slen=" << slen;
            EXPECT_EQ(to_std_sv(res->v.view()), payload);
        }
    }

    // 2. Escapes at offset k for every k in 0..66 across exact boundary lengths.
    struct EscCase {
        std::string_view esc_seq;
        std::string_view decoded;
    };

    const EscCase esc_cases[] = {
        {"\\n", "\n"}, {"\\\"", "\""}, {"\\\\", "\\"}, {"\\/", "/"}, {"\\u0041", "A"}, {"\\uD834\\uDD1E", "\xF0\x9D\x84\x9E"},
    };
    const base::usize total_targets[] = {16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 80, 96};
    for (base::usize k = 0; k <= 66; ++k) {
        const std::string prefix(k, 'p');
        for (const auto &ec : esc_cases) {
            // Minimal length: escape right at k followed immediately by closing quote.
            {
                const std::string quoted = std::string("\"") + prefix + std::string(ec.esc_seq) + "\"";
                const std::string expected = prefix + std::string(ec.decoded);
                const HeapSlice hs(quoted);

                base::JsonReader r(hs.view());
                base::String s;
                ASSERT_TRUE(r.read_string(s)) << "k=" << k << " esc=" << ec.esc_seq;
                EXPECT_TRUE(r.expect_eof());
                EXPECT_EQ(to_std_sv(s.view()), expected);

                const auto dom = base::parse_json(hs.view());
                ASSERT_TRUE(dom.has_value()) << "k=" << k << " esc=" << ec.esc_seq;
                EXPECT_EQ(to_std_sv(dom->str_or()), expected);
            }
            // Padded so raw input hits exact 16B/32B boundaries after the escape.
            if (ec.esc_seq == "\\n" || ec.esc_seq == "\\uD834\\uDD1E") {
                for (base::usize target : total_targets) {
                    if (target <= k + ec.esc_seq.size() + 2) continue;
                    const base::usize suffix_len = target - k - ec.esc_seq.size() - 2;
                    const std::string suffix(suffix_len, 's');
                    const std::string quoted = std::string("\"") + prefix + std::string(ec.esc_seq) + suffix + "\"";
                    ASSERT_EQ(quoted.size(), target);
                    const std::string expected = prefix + std::string(ec.decoded) + suffix;
                    const HeapSlice hs(quoted);

                    base::JsonReader r(hs.view());
                    base::String s;
                    ASSERT_TRUE(r.read_string(s)) << "k=" << k << " target=" << target;
                    EXPECT_EQ(to_std_sv(s.view()), expected);

                    const auto dom = base::parse_json(hs.view());
                    ASSERT_TRUE(dom.has_value()) << "k=" << k << " target=" << target;
                    EXPECT_EQ(to_std_sv(dom->str_or()), expected);
                }
            }
        }
    }

    // 3. Unescaped control character (0x00, 0x01, 0x1F) at every offset k in 0..66.
    for (base::usize k = 0; k <= 66; ++k) {
        for (char ctl : {'\x00', '\x01', '\x1F'}) {
            for (base::usize tail_len : {base::usize{0}, base::usize{16}, base::usize{33}}) {
                std::string raw = std::string("\"") + std::string(k, 'a');
                raw.push_back(ctl);
                raw.append(tail_len, 'b');
                raw.push_back('"');
                const HeapSlice hs(raw);

                base::JsonReader r(hs.view());
                base::String out;
                EXPECT_FALSE(r.read_string(out)) << "k=" << k << " tail=" << tail_len;
                EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidString);
                EXPECT_EQ(r.error().offset, 1u + k);

                const auto dom = base::parse_json(hs.view());
                EXPECT_FALSE(dom.has_value());
                EXPECT_EQ(dom.error().code, base::JsonErrorCode::InvalidString);
            }
        }
    }

    // 4. UTF-8 multibyte (2B, 3B, 4B) crossing 16B & 32B boundaries for offsets k in 0..66.
    const std::string_view utf8_seqs[] = {
        "\xC3\xA9",         // U+00E9 (2 bytes)
        "\xE4\xBA\xA4",     // U+4EA4 (3 bytes)
        "\xF0\x9D\x84\x9E", // U+1D11E (4 bytes, treble clef)
    };
    for (base::usize k = 0; k <= 66; ++k) {
        for (std::string_view seq : utf8_seqs) {
            for (base::usize tail : {base::usize{0}, base::usize{1}, base::usize{17}, base::usize{33}}) {
                const std::string expected = std::string(k, 'a') + std::string(seq) + std::string(tail, 'z');
                const HeapSlice hs(std::string("\"") + expected + "\"");

                base::JsonReader r(hs.view());
                base::String s;
                ASSERT_TRUE(r.read_string(s)) << "k=" << k << " seq_len=" << seq.size() << " tail=" << tail;
                EXPECT_TRUE(r.expect_eof());
                EXPECT_EQ(to_std_sv(s.view()), expected);

                const auto dom = base::parse_json(hs.view());
                ASSERT_TRUE(dom.has_value());
                EXPECT_EQ(to_std_sv(dom->str_or()), expected);
            }
        }
    }

    // Pure consecutive multibyte UTF-8 runs (1..30 codepoints, spanning 4..120 bytes).
    for (base::usize reps = 1; reps <= 30; ++reps) {
        std::string expected;
        for (base::usize r_idx = 0; r_idx < reps; ++r_idx) {
            expected += utf8_seqs[r_idx % 3];
        }
        const HeapSlice hs(std::string("\"") + expected + "\"");
        base::JsonReader r(hs.view());
        base::String s;
        ASSERT_TRUE(r.read_string(s)) << "reps=" << reps;
        EXPECT_EQ(to_std_sv(s.view()), expected);
        const auto dom = base::parse_json(hs.view());
        ASSERT_TRUE(dom.has_value()) << "reps=" << reps;
        EXPECT_EQ(to_std_sv(dom->str_or()), expected);
    }

    // Invalid UTF-8 at offsets 0..66 (validate_utf8=true rejects, validate_utf8=false accepts).
    const std::string_view bad_utf8[] = {
        "\x80",             // lone continuation
        "\xC0\xAF",         // overlong
        "\xED\xA0\x80",     // UTF-16 surrogate
        "\xF4\x90\x80\x80", // > U+10FFFF
        "\xE4\xBA",         // truncated 3-byte before quote
    };
    for (base::usize k = 0; k <= 66; ++k) {
        for (std::string_view bad : bad_utf8) {
            const std::string expected = std::string(k, 'x') + std::string(bad);
            const HeapSlice hs(std::string("\"") + expected + "\"");

            const auto strict_dom = base::parse_json(hs.view(), {.validate_utf8 = true});
            EXPECT_FALSE(strict_dom.has_value()) << "k=" << k;
            EXPECT_EQ(strict_dom.error().code, base::JsonErrorCode::InvalidUtf8);
            EXPECT_EQ(strict_dom.error().offset, 1u + k);

            const auto lax_dom = base::parse_json(hs.view(), {.validate_utf8 = false});
            ASSERT_TRUE(lax_dom.has_value()) << "k=" << k;
            EXPECT_EQ(to_std_sv(lax_dom->str_or()), expected);
        }
    }

    // 5. Unterminated strings of every total buffer length 1..96 (no closing quote, exact HeapSlice).
    for (base::usize len = 1; len <= 96; ++len) {
        std::string unterminated(len, 'a');
        unterminated[0] = '"';
        const HeapSlice hs_ascii(unterminated);
        base::JsonReader r1(hs_ascii.view());
        base::String out;
        EXPECT_FALSE(r1.read_string(out)) << "len=" << len;
        EXPECT_EQ(r1.error().code, base::JsonErrorCode::UnexpectedEof);
        EXPECT_FALSE(base::parse_json(hs_ascii.view()).has_value());

        if (len >= 2) {
            unterminated[len - 1] = '\\';
            const HeapSlice hs_bs(unterminated);
            base::JsonReader r2(hs_bs.view());
            EXPECT_FALSE(r2.read_string(out)) << "len=" << len;
            EXPECT_EQ(r2.error().code, base::JsonErrorCode::UnexpectedEof);
        }
    }
}

TEST(JsonV060BoundaryTest, SkipValueExactNonNulSweep) {
    // Strings of lengths 0..96 via standalone skip_value, read_raw_value, and embedded {"skip":...,"keep":42}.
    for (base::usize slen = 0; slen <= 96; ++slen) {
        const std::string str_json = std::string("\"") + std::string(slen, 's') + "\"";
        {
            const HeapSlice hs(str_json);
            base::JsonReader r1(hs.view());
            ASSERT_TRUE(r1.skip_value()) << "slen=" << slen;
            EXPECT_TRUE(r1.expect_eof());

            base::JsonReader r2(hs.view());
            base::StrView raw;
            ASSERT_TRUE(r2.read_raw_value(raw)) << "slen=" << slen;
            EXPECT_TRUE(r2.expect_eof());
            EXPECT_EQ(to_std_sv(raw), str_json);
        }
        {
            const HeapSlice hs(std::string("{\"skip\":") + str_json + ",\"keep\":42}");
            base::JsonReader r(hs.view());
            ASSERT_TRUE(r.begin_object());
            bool first = true;
            base::String k;
            int keep_val = 0;
            while (r.next_object_key(first, k)) {
                if (k == "skip") {
                    ASSERT_TRUE(r.skip_value()) << "slen=" << slen;
                } else if (k == "keep") {
                    ASSERT_TRUE(r.read_int(keep_val));
                }
            }
            ASSERT_FALSE(r.has_error());
            EXPECT_TRUE(r.expect_eof());
            EXPECT_EQ(keep_val, 42);
        }
    }

    // Escapes and multibyte UTF-8 at offset k = 0..66 inside skip_value.
    for (base::usize k = 0; k <= 66; ++k) {
        const std::string esc_str = std::string("\"") + std::string(k, 'a') + "\\n\\uD834\\uDD1E" + std::string(17, 'b') + "\"";
        const std::string utf_str = std::string("\"") + std::string(k, 'a') + "\xF0\x9D\x84\x9E\xE4\xBA\xA4" + std::string(17, 'b') + "\"";
        for (const std::string &cand : {esc_str, utf_str}) {
            const HeapSlice hs(cand);
            base::JsonReader r(hs.view());
            ASSERT_TRUE(r.skip_value()) << "k=" << k;
            EXPECT_TRUE(r.expect_eof());
        }
    }

    // Nested objects/arrays with whitespace runs crossing 16B & 32B boundaries.
    for (base::usize ws_len :
         {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{16}, base::usize{17}, base::usize{31}, base::usize{32},
          base::usize{33}, base::usize{47}, base::usize{48}, base::usize{63}, base::usize{64}, base::usize{65}, base::usize{96}}) {
        const std::string ws = make_mixed_ws(ws_len);
        const std::string nested = ws + "{\"a\":" + ws + "[1,true,null,\"abc\",{\"b\":" + ws + "[]" + ws + "}]" + ws + "}" + ws;
        const HeapSlice hs(nested);
        base::JsonReader r(hs.view());
        ASSERT_TRUE(r.skip_value()) << "ws_len=" << ws_len;
        EXPECT_TRUE(r.expect_eof());
    }

    // Numbers (ints & fractional floats) inside skip_value at 15/16/17/21/24/32-byte boundaries.
    for (std::string_view num_lit : {"0", "-12345678", "1234567890123456789", "-98765432.10987654e-12"}) {
        for (base::usize ws : {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{16}, base::usize{17}, base::usize{21},
                               base::usize{24}, base::usize{32}}) {
            const HeapSlice hs(std::string(num_lit) + std::string(ws, ' '));
            base::JsonReader r(hs.view());
            ASSERT_TRUE(r.skip_value()) << "num=" << num_lit << " ws=" << ws;
            EXPECT_TRUE(r.expect_eof());
        }
    }

    // Truncated nested container at every cut offset (ASan over-read trap).
    const std::string complex_doc = "{\"skip\":{\"arr\":[1,2,\"abcdefghijklmnop\",{\"x\":\"\\n\\u0041\"}],\"empty\":{}},\"keep\":42}";
    for (base::usize cut = 0; cut < complex_doc.size(); ++cut) {
        const HeapSlice hs(std::string_view(complex_doc.data(), cut));
        base::JsonReader r(hs.view());
        EXPECT_FALSE(r.skip_value() && r.expect_eof()) << "cut=" << cut;
    }
}

TEST(JsonV060BoundaryTest, NumberParsingBoundaryAndPmaddubsParity) {
    // 1. Exhaustive digit-count (1..19) and digit-pattern (0..9) parity check against scalar reference.
    std::vector<std::string> digit_patterns;
    digit_patterns.reserve(2400);
    for (int d = 1; d <= 19; ++d) {
        for (char c = '1'; c <= '9'; ++c) {
            digit_patterns.push_back(std::string(static_cast<base::usize>(d), c));
        }
        {
            std::string pow10(static_cast<base::usize>(d), '0');
            pow10[0] = '1';
            digit_patterns.push_back(pow10);
        }
        {
            std::string asc;
            std::string desc;
            for (int pos = 0; pos < d; ++pos) {
                asc.push_back(static_cast<char>('0' + ((pos + 1) % 10)));
                desc.push_back(static_cast<char>('0' + (9 - (pos % 10))));
            }
            digit_patterns.push_back(asc);
            digit_patterns.push_back(desc);
        }
        // Per-position digit sweep (tests every SIMD lane of 8-digit / 16-digit / 19-digit reduction).
        for (int pos = 0; pos < d; ++pos) {
            for (char c = '0'; c <= '9'; ++c) {
                if (pos == 0 && c == '0' && d > 1) continue;
                std::string s(static_cast<base::usize>(d), '5');
                if (pos == 0 && c == '0') {
                    s = "0";
                } else {
                    s[static_cast<base::usize>(pos)] = c;
                }
                digit_patterns.push_back(s);
            }
        }
    }
    // Also add 20-digit u64 max boundary.
    digit_patterns.push_back("18446744073709551615");

    const base::usize slack_spaces[] = {0, 1, 2, 4, 8, 15, 16, 17, 21, 24, 31, 32, 33};
    for (const std::string &pat : digit_patterns) {
        const base::u64 expected_u64 = scalar_parse_u64(pat);
        // Standalone exact HeapSlice and critical slack boundaries.
        for (base::usize ws : {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{16}, base::usize{17}, base::usize{21},
                               base::usize{24}, base::usize{32}}) {
            const HeapSlice hs(pat + std::string(ws, ' '));
            base::JsonReader ru(hs.view());
            base::u64 got_u = 0;
            ASSERT_TRUE(ru.read_u64(got_u)) << "pat=" << pat << " ws=" << ws;
            EXPECT_EQ(got_u, expected_u64) << "pat=" << pat;
            EXPECT_TRUE(ru.expect_eof());

            if (expected_u64 <= static_cast<base::u64>(std::numeric_limits<base::i64>::max())) {
                const base::i64 expected_i64 = static_cast<base::i64>(expected_u64);
                base::JsonReader ri(hs.view());
                base::i64 got_i = 0;
                ASSERT_TRUE(ri.read_i64(got_i)) << "pat=" << pat << " ws=" << ws;
                EXPECT_EQ(got_i, expected_i64) << "pat=" << pat;
                EXPECT_TRUE(ri.expect_eof());

                if (pat != "0") {
                    const HeapSlice neg_hs(std::string("-") + pat + std::string(ws, ' '));
                    base::JsonReader rneg(neg_hs.view());
                    base::i64 got_neg = 0;
                    ASSERT_TRUE(rneg.read_i64(got_neg)) << "pat=-" << pat << " ws=" << ws;
                    EXPECT_EQ(got_neg, -expected_i64) << "pat=-" << pat;
                    EXPECT_TRUE(rneg.expect_eof());
                }
            }
            if (expected_u64 <= static_cast<base::u64>(std::numeric_limits<int>::max())) {
                base::JsonReader rint(hs.view());
                int got_int = 0;
                ASSERT_TRUE(rint.read_int(got_int)) << "pat=" << pat << " ws=" << ws;
                EXPECT_EQ(got_int, static_cast<int>(expected_u64));
                EXPECT_TRUE(rint.expect_eof());
            }
        }
    }

    // INT64_MIN & exact overflow boundaries across critical slacks.
    for (base::usize ws : slack_spaces) {
        {
            const HeapSlice hs(std::string("-9223372036854775808") + std::string(ws, ' '));
            base::JsonReader r(hs.view());
            base::i64 v = 0;
            ASSERT_TRUE(r.read_i64(v)) << "ws=" << ws;
            EXPECT_EQ(v, std::numeric_limits<base::i64>::min());
            EXPECT_TRUE(r.expect_eof());
        }
        {
            const HeapSlice hs(std::string("9223372036854775808") + std::string(ws, ' '));
            base::JsonReader r(hs.view());
            base::i64 v = 0;
            EXPECT_FALSE(r.read_i64(v)) << "ws=" << ws;
            EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
        }
        {
            const HeapSlice hs(std::string("-9223372036854775809") + std::string(ws, ' '));
            base::JsonReader r(hs.view());
            base::i64 v = 0;
            EXPECT_FALSE(r.read_i64(v)) << "ws=" << ws;
            EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
        }
        {
            const HeapSlice hs(std::string("18446744073709551616") + std::string(ws, ' '));
            base::JsonReader r(hs.view());
            base::u64 v = 0;
            EXPECT_FALSE(r.read_u64(v)) << "ws=" << ws;
            EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
        }
    }

    // 2. Reflected & DOM boundary sweeps for 1..19-digit ints at exact 15/16/17/21/24/32-byte slack.
    for (int d = 1; d <= 19; ++d) {
        std::string asc;
        for (int pos = 0; pos < d; ++pos) {
            asc.push_back(static_cast<char>('1' + (pos % 9)));
        }
        const base::u64 expected_u = scalar_parse_u64(asc);
        for (base::usize ws : slack_spaces) {
            {
                const HeapSlice hs(std::string("{\"v\":") + asc + "}" + std::string(ws, ' '));
                const auto dom = base::parse_json(hs.view());
                ASSERT_TRUE(dom.has_value()) << "d=" << d << " ws=" << ws;
                EXPECT_EQ(dom->operator[]("v").u64_or(), expected_u);

                const auto u_doc = base::from_json<U64Only>(hs.view());
                ASSERT_TRUE(u_doc.has_value()) << "d=" << d << " ws=" << ws;
                EXPECT_EQ(u_doc->v, expected_u);
            }
            if (expected_u <= static_cast<base::u64>(std::numeric_limits<base::i64>::max())) {
                const base::i64 expected_i = static_cast<base::i64>(expected_u);
                const HeapSlice hs_neg(std::string("{\"v\":-") + asc + "}" + std::string(ws, ' '));
                const auto i_doc = base::from_json<I64Only>(hs_neg.view());
                ASSERT_TRUE(i_doc.has_value()) << "d=" << d << " ws=" << ws;
                EXPECT_EQ(i_doc->v, -expected_i);
            }
        }
    }

    // Vector of 1..19-digit numbers hitting array-tail slack boundaries.
    {
        std::string arr_json = "{\"arr\":[";
        std::vector<base::u64> expected_vec;
        for (int d = 1; d <= 19; ++d) {
            std::string num_s;
            for (int pos = 0; pos < d; ++pos) {
                num_s.push_back(static_cast<char>('0' + ((pos + d) % 9) + 1));
            }
            if (d > 1) arr_json.push_back(',');
            arr_json += num_s;
            expected_vec.push_back(scalar_parse_u64(num_s));
        }
        arr_json += "]}";
        for (base::usize ws : slack_spaces) {
            const HeapSlice hs(arr_json + std::string(ws, ' '));
            const auto doc = base::from_json<VecU64Doc>(hs.view());
            ASSERT_TRUE(doc.has_value()) << "ws=" << ws;
            ASSERT_EQ(doc->arr.size(), expected_vec.size());
            for (base::usize i = 0; i < expected_vec.size(); ++i) {
                EXPECT_EQ(doc->arr[i], expected_vec[i]) << "i=" << i;
            }
        }
    }

    // 3. Fractional floats (1..16 int digits + '.' + 1..16 frac digits) at 15/16/17/21/24/32-byte boundaries.
    std::vector<std::string> float_lits = {
        "0.0",
        "-0.0",
        "0.5",
        "-123.456",
        "1.2345678901234567",
        "1234567890123456.5",
        "0.0000000123456789",
        "-98765432.10987654e-12",
        "3.141592653589793e+10",
    };
    for (int idig = 1; idig <= 16; idig += 3) {
        for (int fdig = 1; fdig <= 16; fdig += 3) {
            std::string s;
            for (int k = 0; k < idig; ++k) s.push_back(static_cast<char>('1' + (k % 9)));
            s.push_back('.');
            for (int k = 0; k < fdig; ++k) s.push_back(static_cast<char>('0' + ((k + 3) % 10)));
            float_lits.push_back(s);
            float_lits.push_back("-" + s);
        }
    }
    for (const std::string &lit : float_lits) {
        const double expected = scalar_parse_f64(lit);
        for (base::usize ws : {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{16}, base::usize{17}, base::usize{21},
                               base::usize{24}, base::usize{32}}) {
            {
                const HeapSlice hs(lit + std::string(ws, ' '));
                base::JsonReader r(hs.view());
                double got = 0.0;
                ASSERT_TRUE(r.read_f64(got)) << "lit=" << lit << " ws=" << ws;
                EXPECT_EQ(bits_of(got), bits_of(expected)) << "lit=" << lit;
                EXPECT_TRUE(r.expect_eof());
            }
            {
                const HeapSlice hs(std::string("{\"v\":") + lit + "}" + std::string(ws, ' '));
                const auto fdoc = base::from_json<F64Only>(hs.view());
                ASSERT_TRUE(fdoc.has_value()) << "lit=" << lit << " ws=" << ws;
                EXPECT_EQ(bits_of(fdoc->v), bits_of(expected)) << "lit=" << lit;

                const auto dom = base::parse_json(hs.view());
                ASSERT_TRUE(dom.has_value()) << "lit=" << lit << " ws=" << ws;
                EXPECT_EQ(bits_of(dom->operator[]("v").f64_or()), bits_of(expected)) << "lit=" << lit;
            }
        }
    }
}

// --- 2. Imperative JsonWriter comprehensive parity & safety suite ---

TEST(JsonV060WriterTest, SelfAliasingSafety) {
    for (bool use_ext : {false, true}) {
        for (int indent : {-1, 2}) {
            const base::JsonWriteOptions opts{.indent = indent};

            // A. write_string(w.view()) across SSO (<= 15B) and heap (> 16B) forcing multiple reallocations.
            {
                base::StrBuf ext;
                base::JsonWriter w = use_ext ? base::JsonWriter(ext, opts) : base::JsonWriter(opts);
                std::string ref_json = "[";
                w.begin_array();

                // Seed with SSO value so w.view() starts <= 15B ("[\"a\"" = 5B or "[\n  \"a\"" = 8B).
                w.write_string("a");
                if (indent >= 0) ref_json += "\n  ";
                ref_json += "\"a\"";
                EXPECT_EQ(to_std_sv(w.view()), ref_json);

                for (int iter = 0; iter < 10; ++iter) {
                    const std::string cur_copy(w.view().data(), w.view().size());
                    w.write_string(w.view());
                    if (indent >= 0) {
                        ref_json += ",\n  ";
                    } else {
                        ref_json.push_back(',');
                    }
                    ref_json += expected_json_escaped(cur_copy, false, false);
                    EXPECT_EQ(to_std_sv(w.view()), ref_json) << "iter=" << iter << " use_ext=" << use_ext;
                }
                w.end_array();
                if (indent >= 0) ref_json += "\n";
                ref_json.push_back(']');
                EXPECT_EQ(to_std_sv(w.view()), ref_json);
                if (use_ext) {
                    EXPECT_EQ(to_std_sv(ext.view()), ref_json);
                }
            }

            // B. key(w.view()) across SSO and heap, forcing buffer growth.
            {
                base::StrBuf ext;
                base::JsonWriter w = use_ext ? base::JsonWriter(ext, opts) : base::JsonWriter(opts);
                base::JsonWriter ref(opts);
                w.begin_object();
                ref.begin_object();
                for (int step = 0; step < 8; ++step) {
                    const std::string k_copy(w.view().data(), w.view().size());
                    w.key(w.view());
                    ref.key(to_base_sv(k_copy));
                    w.write_int(step);
                    ref.write_int(step);
                    EXPECT_EQ(w.view(), ref.view()) << "step=" << step;
                }
                w.end_object();
                ref.end_object();
                EXPECT_EQ(w.view(), ref.view());
            }

            // C. write_raw(w.view()) when w.view() is valid JSON (SSO -> heap growth).
            {
                base::StrBuf ext;
                base::JsonWriter w = use_ext ? base::JsonWriter(ext, opts) : base::JsonWriter(opts);
                base::JsonWriter ref(opts);
                w.begin_array();
                ref.begin_array();
                w.write_int(1);
                ref.write_int(1);
                w.write_int(2);
                ref.write_int(2);
                w.end_array();
                ref.end_array();
                // Wrap into outer array and feed w.view() slices to write_raw / write_string / key.
                for (base::usize sub_len : {base::usize{1}, base::usize{3}, base::usize{5}, w.view().size()}) {
                    const std::string slice_copy(w.view().data(), sub_len);
                    base::StrBuf ext2;
                    base::JsonWriter w2 = use_ext ? base::JsonWriter(ext2, opts) : base::JsonWriter(opts);
                    base::JsonWriter ref2(opts);
                    w2.begin_array();
                    ref2.begin_array();
                    // Make prefix grow past heap (> 32B) first.
                    w2.write_string("0123456789abcdef0123456789abcdef");
                    ref2.write_string("0123456789abcdef0123456789abcdef");
                    const base::StrView v = w2.view();
                    const base::usize off = v.size() >= sub_len ? (v.size() - sub_len) : 0;
                    const base::StrView sub = v.substr(off, sub_len);
                    const std::string sub_copy(sub.data(), sub.size());
                    w2.write_string(sub);
                    ref2.write_string(to_base_sv(sub_copy));
                    w2.begin_object();
                    ref2.begin_object();
                    const base::StrView v_obj = w2.view();
                    const base::StrView key_sub = v_obj.substr(1, v_obj.size() > 20 ? 18 : v_obj.size() - 1);
                    const std::string key_copy(key_sub.data(), key_sub.size());
                    w2.key(key_sub);
                    ref2.key(to_base_sv(key_copy));
                    w2.write_raw("123");
                    ref2.write_raw("123");
                    w2.end_object();
                    ref2.end_object();
                    w2.end_array();
                    ref2.end_array();
                    EXPECT_EQ(w2.view(), ref2.view());
                }

                // Direct write_raw(w.view()) self-aliasing (with array prefix `[1,2]` -> `[1,2]` inside `[`).
                base::StrBuf ext3;
                base::JsonWriter w3 = use_ext ? base::JsonWriter(ext3, opts) : base::JsonWriter(opts);
                base::JsonWriter ref3(opts);
                w3.begin_array();
                ref3.begin_array();
                w3.write_raw("{\"a\":[1,2,3,4,5,6,7,8,9,10]}");
                ref3.write_raw("{\"a\":[1,2,3,4,5,6,7,8,9,10]}");
                for (int r = 0; r < 4; ++r) {
                    const base::StrView tail = w3.view().substr(1);
                    const std::string tail_copy(tail.data(), tail.size());
                    w3.write_raw(tail);
                    ref3.write_raw(to_base_sv(tail_copy));
                    EXPECT_EQ(w3.view(), ref3.view());
                }
                w3.end_array();
                ref3.end_array();
                EXPECT_EQ(w3.view(), ref3.view());
            }
        }
    }
}

TEST(JsonV060WriterTest, ViewInvarianceAndIncrementalOutput) {
    for (int indent : {-1, 0, 2}) {
        for (bool use_ext : {false, true}) {
            base::StrBuf ext;
            const base::JsonWriteOptions opts{.indent = indent};
            base::JsonWriter w = use_ext ? base::JsonWriter(ext, opts) : base::JsonWriter(opts);

            auto check_step = [&](std::string_view expected, const char *step_name) {
                const base::StrView v1 = w.view();
                const base::StrView v2 = w.view();
                EXPECT_EQ(to_std_sv(v1), expected) << "step=" << step_name << " indent=" << indent << " ext=" << use_ext;
                EXPECT_EQ(v1, v2) << "step=" << step_name;
                EXPECT_EQ(v1.data(), v2.data()) << "step=" << step_name;
                if (use_ext) {
                    EXPECT_EQ(ext.view(), v1) << "step=" << step_name;
                    EXPECT_EQ(ext.view().data(), v1.data()) << "step=" << step_name;
                }
            };

            const bool compact = (indent < 0);
            const std::string ind1 = indent == 2 ? "  " : "";
            const std::string ind2 = indent == 2 ? "    " : "";
            const std::string nl = compact ? "" : "\n";
            const std::string sp = compact ? "" : " ";

            std::string acc;
            check_step(acc, "init");

            w.begin_object();
            acc += "{";
            check_step(acc, "begin_object");

            w.key("s");
            acc += nl + ind1 + "\"s\":" + sp;
            check_step(acc, "key_s");

            w.write_string("hi");
            acc += "\"hi\"";
            check_step(acc, "write_string");

            w.key("i");
            acc += "," + nl + ind1 + "\"i\":" + sp;
            check_step(acc, "key_i");

            w.write_int(-42);
            acc += "-42";
            check_step(acc, "write_int");

            w.key("i64");
            acc += "," + nl + ind1 + "\"i64\":" + sp;
            check_step(acc, "key_i64");

            w.write_i64(9000000000000000001LL);
            acc += "9000000000000000001";
            check_step(acc, "write_i64");

            w.key("u64");
            acc += "," + nl + ind1 + "\"u64\":" + sp;
            check_step(acc, "key_u64");

            w.write_u64(18446744073709551615ULL);
            acc += "18446744073709551615";
            check_step(acc, "write_u64");

            w.key("f");
            acc += "," + nl + ind1 + "\"f\":" + sp;
            check_step(acc, "key_f");

            w.write_f64(1.5);
            acc += "1.5";
            check_step(acc, "write_f64");

            w.key("b");
            acc += "," + nl + ind1 + "\"b\":" + sp;
            check_step(acc, "key_b");

            w.write_bool(true);
            acc += "true";
            check_step(acc, "write_bool");

            w.key("n");
            acc += "," + nl + ind1 + "\"n\":" + sp;
            check_step(acc, "key_n");

            w.write_null();
            acc += "null";
            check_step(acc, "write_null");

            w.key("arr");
            acc += "," + nl + ind1 + "\"arr\":" + sp;
            check_step(acc, "key_arr");

            w.begin_array();
            acc += "[";
            check_step(acc, "begin_array");

            w.write_bool(false);
            acc += nl + ind2 + "false";
            check_step(acc, "arr_bool");

            w.begin_array();
            acc += "," + nl + ind2 + "[";
            check_step(acc, "arr_empty_begin");

            w.end_array();
            acc += "]";
            check_step(acc, "arr_empty_end");

            w.begin_object();
            acc += "," + nl + ind2 + "{";
            check_step(acc, "obj_empty_begin");

            w.end_object();
            acc += "}";
            check_step(acc, "obj_empty_end");

            w.end_array();
            acc += nl + ind1 + "]";
            check_step(acc, "end_array");

            w.end_object();
            acc += nl + "}";
            check_step(acc, "end_object");

            // Check round-trip & clear/take/move semantics.
            const auto parsed = base::parse_json(w.view());
            ASSERT_TRUE(parsed.has_value());

            if (!use_ext) {
                base::JsonWriter moved(base::move(w));
                EXPECT_EQ(to_std_sv(moved.view()), acc);
                const base::String taken = moved.take();
                EXPECT_EQ(to_std_sv(taken.view()), acc);
                EXPECT_TRUE(moved.view().empty());
                moved.write_int(7);
                EXPECT_EQ(to_std_sv(moved.view()), "7");
                moved.clear();
                EXPECT_TRUE(moved.view().empty());
            } else {
                w.clear();
                EXPECT_TRUE(w.view().empty());
                EXPECT_TRUE(ext.empty());
            }

            // Verify array_scope() and object_scope() RAII wrappers produce identical incremental & final output.
            {
                base::StrBuf scope_ext;
                base::JsonWriter ws = use_ext ? base::JsonWriter(scope_ext, opts) : base::JsonWriter(opts);
                {
                    auto obj = ws.object_scope();
                    ws.key("arr");
                    {
                        auto arr = ws.array_scope();
                        ws.write_int(1);
                        ws.write_bool(true);
                    }
                    const std::string mid =
                        std::string("{") + nl + ind1 + "\"arr\":" + sp + "[" + nl + ind2 + "1," + nl + ind2 + "true" + nl + ind1 + "]";
                    EXPECT_EQ(to_std_sv(ws.view()), mid);
                }
                const std::string fin = std::string("{") + nl + ind1 + "\"arr\":" + sp + "[" + nl + ind2 + "1," + nl + ind2 + "true" + nl +
                                        ind1 + "]" + nl + "}";
                EXPECT_EQ(to_std_sv(ws.view()), fin);
            }
        }
    }
}

TEST(JsonV060WriterTest, KeyAndStringFastPathEdgeCases) {
    // 1. Key and string lengths 0..40 crossing 15/16/31/32B boundaries with plain ASCII and embedded specials.
    for (bool esc_slash : {false, true}) {
        for (bool esc_del : {false, true}) {
            for (bool repair : {false, true}) {
                const base::JsonWriteOptions opts{
                    .indent = -1,
                    .escape_slash = esc_slash,
                    .escape_del = esc_del,
                    .repair_invalid_utf8 = repair,
                };

                // Sweep lengths 0..40 for plain keys & values.
                for (base::usize len = 0; len <= 40; ++len) {
                    std::string s(len, 'k');
                    for (base::usize i = 0; i < len; ++i) {
                        s[i] = static_cast<char>('a' + (i % 26));
                    }
                    base::JsonWriter w(opts);
                    w.begin_object();
                    w.key(to_base_sv(s));
                    w.write_string(to_base_sv(s));
                    w.end_object();
                    const std::string expected = std::string("{\"") + s + "\":\"" + s + "\"}";
                    EXPECT_EQ(to_std_sv(w.view()), expected) << "len=" << len;
                }

                // Every control byte 0x00..0x1F plus '"', '\\', '/', 0x7F at offsets near 0, 15, 16, 31, 32.
                std::vector<unsigned char> specials;
                for (unsigned int b = 0; b <= 0x1Fu; ++b) {
                    specials.push_back(static_cast<unsigned char>(b));
                }
                specials.push_back('"');
                specials.push_back('\\');
                specials.push_back('/');
                specials.push_back(0x7Fu);

                for (base::usize pos : {base::usize{0}, base::usize{15}, base::usize{16}, base::usize{31}, base::usize{32}}) {
                    for (unsigned char sp_byte : specials) {
                        std::string raw(pos + 8, 'x');
                        raw[pos] = static_cast<char>(sp_byte);

                        base::JsonWriter w(opts);
                        w.begin_object();
                        w.key(to_base_sv(raw));
                        w.write_string(to_base_sv(raw));
                        w.end_object();

                        const std::string q = expected_json_escaped(raw, esc_slash, esc_del);
                        const std::string expected = std::string("{") + q + ":" + q + "}";
                        EXPECT_EQ(to_std_sv(w.view()), expected) << "pos=" << pos << " byte=" << static_cast<unsigned int>(sp_byte)
                                                                 << " esc_slash=" << esc_slash << " esc_del=" << esc_del;

                        const auto parsed = base::parse_json(w.view());
                        ASSERT_TRUE(parsed.has_value());
                        EXPECT_EQ(to_std_sv((*parsed)[to_base_sv(raw)].str_or()), raw);
                    }
                }

                // Valid and invalid UTF-8 sequences at boundary offsets.
                const std::string valid_utf8 =
                    std::string(15, 'a') + "\xC3\xA9" + std::string(14, 'b') + "\xE4\xBA\xA4" + "\xF0\x9D\x84\x9E" + "end";
                {
                    base::JsonWriter w(opts);
                    w.begin_object();
                    w.key(to_base_sv(valid_utf8));
                    w.write_string(to_base_sv(valid_utf8));
                    w.end_object();
                    const std::string expected = std::string("{\"") + valid_utf8 + "\":\"" + valid_utf8 + "\"}";
                    EXPECT_EQ(to_std_sv(w.view()), expected);
                }

                const std::string_view invalid_samples[] = {
                    "\x80", "\xFF", "\xC0\xAF", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80",
                };
                for (std::string_view bad : invalid_samples) {
                    const std::string raw = std::string(15, 'a') + std::string(bad) + std::string(17, 'b');
                    base::JsonWriter w(opts);
                    w.begin_object();
                    w.key(to_base_sv(raw));
                    w.write_string(to_base_sv(raw));
                    w.end_object();
                    const base::String repaired = base::repair_utf8(to_base_sv(raw));
                    const std::string expected_body = repair ? std::string(repaired.data(), repaired.size()) : raw;
                    const std::string expected = std::string("{\"") + expected_body + "\":\"" + expected_body + "\"}";
                    EXPECT_EQ(to_std_sv(w.view()), expected) << "repair=" << repair;
                }
            }
        }
    }
}

TEST(JsonV060WriterTest, IntegerAndDeepNestingEdgeCases) {
    // 1. Complete -10000..10000 sweep for write_int and write_i64, and 0..10000 for write_u64.
    {
        base::JsonWriter w;
        w.begin_array();
        std::string expected = "[";
        for (int v = -10000; v <= 10000; ++v) {
            if (v > -10000) expected.push_back(',');
            w.write_int(v);
            expected += std::to_string(v);
        }
        w.end_array();
        expected.push_back(']');
        EXPECT_EQ(to_std_sv(w.view()), expected);
    }
    {
        base::JsonWriter w;
        w.begin_array();
        std::string expected = "[";
        for (base::i64 v = -10000; v <= 10000; ++v) {
            if (v > -10000) expected.push_back(',');
            w.write_i64(v);
            expected += std::to_string(v);
        }
        w.end_array();
        expected.push_back(']');
        EXPECT_EQ(to_std_sv(w.view()), expected);
    }
    {
        base::JsonWriter w;
        w.begin_array();
        std::string expected = "[";
        for (base::u64 v = 0; v <= 10000; ++v) {
            if (v > 0) expected.push_back(',');
            w.write_u64(v);
            expected += std::to_string(v);
        }
        w.end_array();
        expected.push_back(']');
        EXPECT_EQ(to_std_sv(w.view()), expected);
    }

    // 2. Extreme integer boundaries & special doubles.
    {
        base::JsonWriter w;
        w.begin_array();
        w.write_int(std::numeric_limits<int>::min());
        w.write_int(std::numeric_limits<int>::max());
        w.write_i64(std::numeric_limits<base::i64>::min());
        w.write_i64(std::numeric_limits<base::i64>::max());
        w.write_i64(-100000000LL);
        w.write_i64(-10000000000000000LL);
        w.write_u64(0ULL);
        w.write_u64(99999999ULL);
        w.write_u64(100000000ULL);
        w.write_u64(9999999999999999ULL);
        w.write_u64(10000000000000000ULL);
        w.write_u64(std::numeric_limits<base::u64>::max());
        w.write_f64(std::numeric_limits<double>::quiet_NaN());
        w.write_f64(std::numeric_limits<double>::infinity());
        w.write_f64(-std::numeric_limits<double>::infinity());
        w.end_array();
        EXPECT_EQ(to_std_sv(w.view()), "[-2147483648,2147483647,-9223372036854775808,9223372036854775807,-100000000,-10000000000000000,"
                                       "0,99999999,100000000,9999999999999999,10000000000000000,18446744073709551615,null,null,null]");
    }

    // 3. Deep container nesting (depth = 40 > SmallVec<u8, 32> inline capacity, plus depth = 64).
    for (int depth : {40, 64}) {
        base::Json dom_leaf("leaf");
        for (int d = depth - 1; d >= 0; --d) {
            if ((d & 1) == 0) {
                base::JsonObject o;
                o.push_back("n", base::move(dom_leaf));
                dom_leaf = base::Json(base::move(o));
            } else {
                base::JsonArray a;
                a.push_back(base::move(dom_leaf));
                dom_leaf = base::Json(base::move(a));
            }
        }

        for (int indent : {-1, 0, 2}) {
            const base::JsonWriteOptions opts{.indent = indent};
            const base::String dom_str = base::dump_json(dom_leaf, opts);

            base::StrBuf ext;
            for (bool use_ext : {false, true}) {
                base::JsonWriter w = use_ext ? base::JsonWriter(ext, opts) : base::JsonWriter(opts);
                for (int d = 0; d < depth; ++d) {
                    if ((d & 1) == 0) {
                        w.begin_object();
                        w.key("n");
                    } else {
                        w.begin_array();
                    }
                }
                w.write_string("leaf");
                for (int d = depth - 1; d >= 0; --d) {
                    if ((d & 1) == 0) {
                        w.end_object();
                    } else {
                        w.end_array();
                    }
                }
                EXPECT_EQ(w.view(), dom_str.view()) << "depth=" << depth << " indent=" << indent << " ext=" << use_ext;
                ext.clear();
            }

            const auto reparsed = base::parse_json(dom_str.view());
            ASSERT_TRUE(reparsed.has_value());
            EXPECT_EQ(*reparsed, dom_leaf);
        }
    }
}

TEST(JsonV060WriterTest, MnxScoreParityWithReflectAndDom) {
    MnxScore sc;
    sc.global.title = "Symphony No. 9 \"Choral\" \xE4\xBA\xA4\xE5\x93\x8D\xE6\x9B\xB2 \\ test";
    sc.global.version = 4;
    sc.global.tempo = 128.5;

    const char *steps[7] = {"C", "D", "E", "F", "G", "A", "B"};
    for (int p = 0; p < 2; ++p) {
        MnxPart part;
        part.id = p == 0 ? "P1" : "P2";
        part.name = p == 0 ? "Violin I" : "Violoncello";
        for (int m = 0; m < 12; ++m) {
            MnxMeasure meas;
            meas.number = m + 1;
            if (m % 4 == 3) meas.barline = base::String("double");
            MnxSequence seq;
            seq.voice = "v1";
            seq.staff = 1;
            for (int e = 0; e < 3; ++e) {
                MnxEvent ev;
                ev.id = base::String(std::string("e") + std::to_string(p) + "_" + std::to_string(m) + "_" + std::to_string(e));
                ev.duration.base = (e & 1) ? "eighth" : "quarter";
                ev.duration.dots = (e == 0) ? 1 : 0;
                ev.duration.ratio = 1.25;
                if (e == 2) ev.staff = 2;
                if (e == 1) ev.voice = base::String("v2");
                for (int n = 0; n < 2; ++n) {
                    MnxNote note;
                    note.id = base::String(std::string("n") + std::to_string(p) + "_" + std::to_string(m) + "_" + std::to_string(e) + "_" +
                                           std::to_string(n));
                    note.pitch.step = steps[(m + e + n) % 7];
                    note.pitch.octave = 4 + (n & 1);
                    if ((m + e) % 3 == 0) note.pitch.alter = 1;
                    if (n == 1) note.staff = 1;
                    if (n == 1 && (e & 1)) note.tied = true;
                    if (e == 0 && n == 0) {
                        MnxMarkings mk;
                        mk.staccato = true;
                        mk.accent = (m % 2 == 0);
                        mk.tenuto = (m % 3 == 0);
                        mk.dynamic = base::String("mf");
                        note.markings = mk;
                    }
                    ev.notes.push_back(base::move(note));
                }
                seq.content.push_back(base::move(ev));
            }
            meas.sequences.push_back(base::move(seq));
            part.measures.push_back(base::move(meas));
        }
        sc.parts.push_back(base::move(part));
    }

    auto build_dom = [](const MnxScore &s) -> base::Json {
        base::JsonObject global_obj;
        global_obj.push_back("title", base::Json(s.global.title));
        global_obj.push_back("version", base::Json(s.global.version));
        global_obj.push_back("tempo", base::Json(s.global.tempo));

        base::JsonArray parts_arr;
        for (const auto &part : s.parts) {
            base::JsonArray meas_arr;
            for (const auto &meas : part.measures) {
                base::JsonArray seq_arr;
                for (const auto &seq : meas.sequences) {
                    base::JsonArray ev_arr;
                    for (const auto &ev : seq.content) {
                        base::JsonObject dur_obj;
                        dur_obj.push_back("base", base::Json(ev.duration.base));
                        dur_obj.push_back("dots", base::Json(ev.duration.dots));
                        dur_obj.push_back("ratio", base::Json(ev.duration.ratio));

                        base::JsonArray notes_arr;
                        for (const auto &note : ev.notes) {
                            base::JsonObject pitch_obj;
                            pitch_obj.push_back("step", base::Json(note.pitch.step));
                            pitch_obj.push_back("octave", base::Json(note.pitch.octave));
                            if (note.pitch.alter) pitch_obj.push_back("alter", base::Json(*note.pitch.alter));

                            base::JsonObject note_obj;
                            note_obj.push_back("id", base::Json(note.id));
                            note_obj.push_back("pitch", base::Json(base::move(pitch_obj)));
                            if (note.staff) note_obj.push_back("staff", base::Json(*note.staff));
                            if (note.tied.has_value()) note_obj.push_back("tied", base::Json(*note.tied));
                            if (note.markings) {
                                base::JsonObject mk_obj;
                                mk_obj.push_back("staccato", base::Json(note.markings->staccato));
                                mk_obj.push_back("accent", base::Json(note.markings->accent));
                                mk_obj.push_back("tenuto", base::Json(note.markings->tenuto));
                                if (note.markings->dynamic) mk_obj.push_back("dynamic", base::Json(*note.markings->dynamic));
                                note_obj.push_back("markings", base::Json(base::move(mk_obj)));
                            }
                            notes_arr.push_back(base::Json(base::move(note_obj)));
                        }

                        base::JsonObject ev_obj;
                        ev_obj.push_back("id", base::Json(ev.id));
                        ev_obj.push_back("duration", base::Json(base::move(dur_obj)));
                        ev_obj.push_back("notes", base::Json(base::move(notes_arr)));
                        if (ev.staff) ev_obj.push_back("staff", base::Json(*ev.staff));
                        if (ev.voice) ev_obj.push_back("voice", base::Json(*ev.voice));
                        ev_arr.push_back(base::Json(base::move(ev_obj)));
                    }
                    base::JsonObject seq_obj;
                    seq_obj.push_back("voice", base::Json(seq.voice));
                    seq_obj.push_back("staff", base::Json(seq.staff));
                    seq_obj.push_back("content", base::Json(base::move(ev_arr)));
                    seq_arr.push_back(base::Json(base::move(seq_obj)));
                }
                base::JsonObject meas_obj;
                meas_obj.push_back("number", base::Json(meas.number));
                if (meas.barline) meas_obj.push_back("barline", base::Json(*meas.barline));
                meas_obj.push_back("sequences", base::Json(base::move(seq_arr)));
                meas_arr.push_back(base::Json(base::move(meas_obj)));
            }
            base::JsonObject part_obj;
            part_obj.push_back("id", base::Json(part.id));
            part_obj.push_back("name", base::Json(part.name));
            part_obj.push_back("measures", base::Json(base::move(meas_arr)));
            parts_arr.push_back(base::Json(base::move(part_obj)));
        }

        base::JsonObject root;
        root.push_back("global", base::Json(base::move(global_obj)));
        root.push_back("parts", base::Json(base::move(parts_arr)));
        return base::Json(base::move(root));
    };

    auto write_imperative = [](base::JsonWriter &w, const MnxScore &s) {
        w.begin_object();
        w.key("global");
        w.begin_object();
        w.key("title");
        w.write_string(s.global.title.view());
        w.key("version");
        w.write_int(s.global.version);
        w.key("tempo");
        w.write_f64(s.global.tempo);
        w.end_object();

        w.key("parts");
        w.begin_array();
        for (const auto &part : s.parts) {
            w.begin_object();
            w.key("id");
            w.write_string(part.id.view());
            w.key("name");
            w.write_string(part.name.view());
            w.key("measures");
            w.begin_array();
            for (const auto &meas : part.measures) {
                w.begin_object();
                w.key("number");
                w.write_int(meas.number);
                if (meas.barline) {
                    w.key("barline");
                    w.write_string(meas.barline->view());
                }
                w.key("sequences");
                w.begin_array();
                for (const auto &seq : meas.sequences) {
                    w.begin_object();
                    w.key("voice");
                    w.write_string(seq.voice.view());
                    w.key("staff");
                    w.write_int(seq.staff);
                    w.key("content");
                    w.begin_array();
                    for (const auto &ev : seq.content) {
                        w.begin_object();
                        w.key("id");
                        w.write_string(ev.id.view());
                        w.key("duration");
                        w.begin_object();
                        w.key("base");
                        w.write_string(ev.duration.base.view());
                        w.key("dots");
                        w.write_int(ev.duration.dots);
                        w.key("ratio");
                        w.write_f64(ev.duration.ratio);
                        w.end_object();
                        w.key("notes");
                        w.begin_array();
                        for (const auto &note : ev.notes) {
                            w.begin_object();
                            w.key("id");
                            w.write_string(note.id.view());
                            w.key("pitch");
                            w.begin_object();
                            w.key("step");
                            w.write_string(note.pitch.step.view());
                            w.key("octave");
                            w.write_int(note.pitch.octave);
                            if (note.pitch.alter) {
                                w.key("alter");
                                w.write_int(*note.pitch.alter);
                            }
                            w.end_object();
                            if (note.staff) {
                                w.key("staff");
                                w.write_int(*note.staff);
                            }
                            if (note.tied.has_value()) {
                                w.key("tied");
                                w.write_bool(*note.tied);
                            }
                            if (note.markings) {
                                w.key("markings");
                                w.begin_object();
                                w.key("staccato");
                                w.write_bool(note.markings->staccato);
                                w.key("accent");
                                w.write_bool(note.markings->accent);
                                w.key("tenuto");
                                w.write_bool(note.markings->tenuto);
                                if (note.markings->dynamic) {
                                    w.key("dynamic");
                                    w.write_string(note.markings->dynamic->view());
                                }
                                w.end_object();
                            }
                            w.end_object();
                        }
                        w.end_array();
                        if (ev.staff) {
                            w.key("staff");
                            w.write_int(*ev.staff);
                        }
                        if (ev.voice) {
                            w.key("voice");
                            w.write_string(ev.voice->view());
                        }
                        w.end_object();
                    }
                    w.end_array();
                    w.end_object();
                }
                w.end_array();
                w.end_object();
            }
            w.end_array();
            w.end_object();
        }
        w.end_array();
        w.end_object();
    };

    const base::Json dom = build_dom(sc);
    for (int indent : {-1, 0, 2}) {
        const base::JsonWriteOptions opts{.indent = indent};
        const base::String reflect_out = base::to_json(sc, opts);
        const base::String dom_out = base::dump_json(dom, opts);

        base::JsonWriter w(opts);
        write_imperative(w, sc);
        const base::String imp_out = w.take();

        EXPECT_EQ(reflect_out, dom_out) << "indent=" << indent;
        EXPECT_EQ(imp_out, reflect_out) << "indent=" << indent;

        const auto round_sc = base::from_json<MnxScore>(imp_out.view());
        ASSERT_TRUE(round_sc.has_value()) << "indent=" << indent;
        EXPECT_EQ(*round_sc, sc);

        const auto round_dom = base::parse_json(imp_out.view());
        ASSERT_TRUE(round_dom.has_value()) << "indent=" << indent;
        EXPECT_EQ(*round_dom, dom);
    }
}

} // namespace
