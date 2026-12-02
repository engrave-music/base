#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <base/json.h>
#include <gtest/gtest.h>

namespace {

// Exact-size heap allocation with NO trailing NUL byte so ASan traps any 1-byte or SWAR/SIMD over-read past end.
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

[[nodiscard]] inline std::string_view to_std_sv(base::StrView sv) noexcept { return std::string_view(sv.data(), sv.size()); }

[[nodiscard]] bool is_zero_copy_in(base::StrView out, base::StrView input) noexcept {
    if (!out.data() || !input.data()) return false;
    const base::uptr lo = reinterpret_cast<base::uptr>(input.data());
    const base::uptr hi = lo + input.size();
    const base::uptr p_lo = reinterpret_cast<base::uptr>(out.data());
    const base::uptr p_hi = p_lo + out.size();
    return p_lo >= lo && p_hi <= hi;
}

[[nodiscard]] std::string make_ascii_pattern(base::usize len, char base_ch = 'a') {
    std::string out(len, base_ch);
    for (base::usize i = 0; i < len; ++i) {
        out[i] = static_cast<char>('a' + (i % 26));
    }
    return out;
}

// Parity helper: runs read_string and read_string_view on identical HeapSlice inputs and asserts 100% matching state.
void assert_read_string_parity(std::string_view raw, base::JsonReadOptions opts = {}, bool expect_zero_copy_if_ok = false,
                               bool expect_scratch_alias_if_ok = false) {
    const HeapSlice hs_ref(raw);
    const HeapSlice hs_view(raw);

    base::JsonReader r_ref(hs_ref.view(), opts);
    base::JsonReader r_view(hs_view.view(), opts);

    base::String s_ref("REF_INIT");
    base::StrView sv_out{};
    base::String scratch("SENTINEL");

    const bool ok_ref = r_ref.read_string(s_ref);
    const bool ok_view = r_view.read_string_view(sv_out, scratch);

    EXPECT_EQ(ok_view, ok_ref) << "input=" << raw;
    EXPECT_EQ(r_view.offset(), r_ref.offset()) << "input=" << raw;
    EXPECT_EQ(r_view.has_error(), r_ref.has_error()) << "input=" << raw;
    EXPECT_EQ(r_view.error(), r_ref.error()) << "input=" << raw;
    if (ok_ref) {
        EXPECT_EQ(to_std_sv(sv_out), to_std_sv(s_ref.view())) << "input=" << raw;
        if (expect_zero_copy_if_ok) {
            EXPECT_TRUE(is_zero_copy_in(sv_out, hs_view.view())) << "input=" << raw;
            EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL") << "scratch modified on unescaped string: " << raw;
        }
        if (expect_scratch_alias_if_ok) {
            EXPECT_EQ(sv_out.data(), scratch.data()) << "escaped string did not point into scratch: " << raw;
        }
    }
}

// Parity helper: runs an entire object key/value loop comparing next_object_key_with_offset vs
// next_object_key_view and next_object_key_view_with_offset on exact-size non-NUL HeapSlices.
void assert_object_loop_parity(std::string_view raw, base::JsonReadOptions opts = {}) {
    const HeapSlice hs_ref(raw);
    const HeapSlice hs_view(raw);
    const HeapSlice hs_view_off(raw);

    base::JsonReader r_ref(hs_ref.view(), opts);
    base::JsonReader r_view(hs_view.view(), opts);
    base::JsonReader r_view_off(hs_view_off.view(), opts);

    const bool b_ref = r_ref.begin_object();
    const bool b_view = r_view.begin_object();
    const bool b_view_off = r_view_off.begin_object();
    ASSERT_EQ(b_view, b_ref) << "raw=" << raw;
    ASSERT_EQ(b_view_off, b_ref) << "raw=" << raw;
    if (!b_ref) {
        EXPECT_EQ(r_view.error(), r_ref.error());
        EXPECT_EQ(r_view_off.error(), r_ref.error());
        EXPECT_EQ(r_view.offset(), r_ref.offset());
        EXPECT_EQ(r_view_off.offset(), r_ref.offset());
        return;
    }

    bool f_ref = true;
    bool f_view = true;
    bool f_view_off = true;
    base::String k_ref;
    base::StrView k_view{};
    base::StrView k_view_off{};
    base::usize ks_ref = 777;
    base::usize ks_view_off = 777;
    base::String scratch1("SENTINEL");
    base::String scratch2("SENTINEL");

    for (int iter = 0; iter < 1024; ++iter) {
        const bool ok_ref = r_ref.next_object_key_with_offset(f_ref, k_ref, ks_ref);
        const bool ok_view = r_view.next_object_key_view(f_view, k_view, scratch1);
        const bool ok_view_off = r_view_off.next_object_key_view_with_offset(f_view_off, k_view_off, ks_view_off, scratch2);

        EXPECT_EQ(ok_view, ok_ref) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(ok_view_off, ok_ref) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(f_view, f_ref) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(f_view_off, f_ref) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(ks_view_off, ks_ref) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(r_view.offset(), r_ref.offset()) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(r_view_off.offset(), r_ref.offset()) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(r_view.error(), r_ref.error()) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(r_view_off.error(), r_ref.error()) << "iter=" << iter << " raw=" << raw;

        if (!ok_ref) break;

        EXPECT_EQ(to_std_sv(k_view), to_std_sv(k_ref.view())) << "iter=" << iter << " raw=" << raw;
        EXPECT_EQ(to_std_sv(k_view_off), to_std_sv(k_ref.view())) << "iter=" << iter << " raw=" << raw;

        const bool skip_ref = r_ref.skip_value();
        const bool skip_view = r_view.skip_value();
        const bool skip_view_off = r_view_off.skip_value();
        EXPECT_EQ(skip_view, skip_ref) << "skip iter=" << iter << " raw=" << raw;
        EXPECT_EQ(skip_view_off, skip_ref) << "skip iter=" << iter << " raw=" << raw;
        if (!skip_ref) {
            EXPECT_EQ(r_view.error(), r_ref.error());
            EXPECT_EQ(r_view_off.error(), r_ref.error());
            EXPECT_EQ(r_view.offset(), r_ref.offset());
            EXPECT_EQ(r_view_off.offset(), r_ref.offset());
            break;
        }
    }

    if (!r_ref.has_error()) {
        EXPECT_EQ(r_view.expect_eof(), r_ref.expect_eof()) << "eof raw=" << raw;
        EXPECT_EQ(r_view_off.expect_eof(), r_ref.expect_eof()) << "eof raw=" << raw;
        EXPECT_EQ(r_view.error(), r_ref.error());
        EXPECT_EQ(r_view_off.error(), r_ref.error());
    }
}

TEST(JsonV061ReaderViewTest, ReadStringViewZeroCopySweepAsciiAndUtf8) {
    // Length sweep 0..96 across exact-size non-NUL buffers, padded fast-path buffers, and leading whitespace variants.
    const std::vector<std::string> prefixes = {"", " ", "\n", "\t", "   \n\t  "};
    const std::vector<std::string> suffixes = {"", "   ", "                    "};
    const std::string heap_sentinel(80, 'S');

    for (base::usize len = 0; len <= 96; ++len) {
        const std::string content = make_ascii_pattern(len);
        for (const std::string &pfx : prefixes) {
            for (const std::string &sfx : suffixes) {
                const std::string json = pfx + "\"" + content + "\"" + sfx;
                const HeapSlice hs(json);

                // SSO sentinel scratch.
                {
                    base::JsonReader r(hs.view());
                    base::StrView out{};
                    base::String scratch("SENTINEL");
                    ASSERT_TRUE(r.read_string_view(out, scratch)) << "len=" << len;
                    EXPECT_EQ(to_std_sv(out), content) << "len=" << len;
                    EXPECT_TRUE(is_zero_copy_in(out, hs.view())) << "len=" << len;
                    EXPECT_EQ(out.data(), hs.view().data() + pfx.size() + 1) << "len=" << len;
                    EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL") << "len=" << len;
                    EXPECT_TRUE(r.expect_eof()) << "len=" << len;
                }

                // Heap-allocated sentinel scratch (verifies fast path does not require is_short(scratch)).
                {
                    base::JsonReader r(hs.view());
                    base::StrView out{};
                    base::String scratch(base::StrView(heap_sentinel.data(), heap_sentinel.size()));
                    const char *const scratch_ptr = scratch.data();
                    ASSERT_TRUE(r.read_string_view(out, scratch)) << "len=" << len;
                    EXPECT_EQ(to_std_sv(out), content) << "len=" << len;
                    EXPECT_TRUE(is_zero_copy_in(out, hs.view())) << "len=" << len;
                    EXPECT_EQ(to_std_sv(scratch.view()), heap_sentinel) << "len=" << len;
                    EXPECT_EQ(scratch.data(), scratch_ptr) << "len=" << len;
                }
            }
        }
    }

    // Valid multibyte UTF-8 (2B, 3B, 4B) across prefix offsets 0..33 and lengths up to 96B.
    const std::vector<std::string> utf8_tokens = {
        "\xC3\xA9",         // U+00E9 'é' (2B)
        "\xE2\x82\xAC",     // U+20AC '€' (3B)
        "\xE4\xB8\xAD",     // U+4E2D '中' (3B)
        "\xF0\x9D\x84\x9E", // U+1D11E '𝄞' (4B)
    };
    for (const std::string &tok : utf8_tokens) {
        for (base::usize pfx_len : {base::usize{0}, base::usize{1}, base::usize{7}, base::usize{8}, base::usize{15}, base::usize{16},
                                    base::usize{17}, base::usize{31}, base::usize{32}, base::usize{33}, base::usize{64}}) {
            for (base::usize tail_len : {base::usize{0}, base::usize{1}, base::usize{15}, base::usize{20}}) {
                const std::string content = make_ascii_pattern(pfx_len) + tok + make_ascii_pattern(tail_len, 'z');
                for (bool validate : {true, false}) {
                    for (bool pad : {false, true}) {
                        const std::string json = "\"" + content + "\"" + (pad ? std::string(24, ' ') : std::string{});
                        const HeapSlice hs(json);
                        base::JsonReader r(hs.view(), {.validate_utf8 = validate});
                        base::StrView out{};
                        base::String scratch("SENTINEL");
                        ASSERT_TRUE(r.read_string_view(out, scratch))
                            << "pfx=" << pfx_len << " tail=" << tail_len << " validate=" << validate;
                        EXPECT_EQ(to_std_sv(out), content);
                        EXPECT_TRUE(is_zero_copy_in(out, hs.view()));
                        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
                        EXPECT_TRUE(r.expect_eof());
                    }
                }
            }
        }
    }
}

TEST(JsonV061ReaderViewTest, NextObjectKeyViewZeroCopySweepAllLengthsAndLayouts) {
    const std::string heap_sentinel(80, 'H');
    for (base::usize len = 0; len <= 96; ++len) {
        const std::string k1 = make_ascii_pattern(len);
        const std::string k2 = make_ascii_pattern(len > 0 ? len - 1 : 0);

        struct Layout {
            const char *name;
            std::string json;
            base::usize off1;
            base::usize off2;
        };

        std::vector<Layout> layouts;
        // 1. Compact exact-size non-NUL.
        {
            std::string j = "{\"" + k1 + "\":1,\"" + k2 + "\":2}";
            const base::usize o1 = 2;
            const base::usize o2 = 2 + k1.size() + 5;
            layouts.push_back({"compact", j, o1, o2});
        }
        // 2. Compact with trailing padding (forces interior >= 18 / >= 19 fast path even for k2).
        {
            std::string j = "{\"" + k1 + "\":1,\"" + k2 + "\":2}                    ";
            const base::usize o1 = 2;
            const base::usize o2 = 2 + k1.size() + 5;
            layouts.push_back({"compact_padded", j, o1, o2});
        }
        // 3. Single-space JSON.
        {
            std::string j = "{ \"" + k1 + "\": 1, \"" + k2 + "\": 2 }                    ";
            const base::usize o1 = 3;
            const base::usize o2 = 3 + k1.size() + 7;
            layouts.push_back({"single_space", j, o1, o2});
        }
        // 4. Single-newline JSON (indent=0 style).
        {
            std::string j = "{\n\"" + k1 + "\":1,\n\"" + k2 + "\":2\n}                    ";
            const base::usize o1 = 3;
            const base::usize o2 = 3 + k1.size() + 6;
            layouts.push_back({"single_newline", j, o1, o2});
        }
        // 5. Pretty multi-whitespace + space before colon.
        {
            std::string j = "{\n  \"" + k1 + "\" : 1 ,\n  \"" + k2 + "\" : 2\n}";
            const base::usize o1 = 5;
            const base::usize o2 = 5 + k1.size() + 11;
            layouts.push_back({"pretty", j, o1, o2});
        }

        for (const Layout &lay : layouts) {
            const HeapSlice hs(lay.json);

            // next_object_key_view
            {
                base::JsonReader r(hs.view());
                ASSERT_TRUE(r.begin_object()) << lay.name << " len=" << len;
                bool first = true;
                base::StrView key{};
                base::String scratch("SENTINEL");

                ASSERT_TRUE(r.next_object_key_view(first, key, scratch)) << lay.name << " len=" << len;
                EXPECT_FALSE(first);
                EXPECT_EQ(to_std_sv(key), k1);
                EXPECT_TRUE(is_zero_copy_in(key, hs.view()));
                EXPECT_EQ(key.data(), hs.view().data() + lay.off1);
                EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
                int v1 = 0;
                ASSERT_TRUE(r.read_int(v1) && v1 == 1);

                ASSERT_TRUE(r.next_object_key_view(first, key, scratch)) << lay.name << " len=" << len;
                EXPECT_FALSE(first);
                EXPECT_EQ(to_std_sv(key), k2);
                EXPECT_TRUE(is_zero_copy_in(key, hs.view()));
                EXPECT_EQ(key.data(), hs.view().data() + lay.off2);
                EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
                int v2 = 0;
                ASSERT_TRUE(r.read_int(v2) && v2 == 2);

                EXPECT_FALSE(r.next_object_key_view(first, key, scratch));
                EXPECT_FALSE(r.has_error());
                EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
                EXPECT_TRUE(r.expect_eof());
            }

            // next_object_key_view_with_offset (with heap-allocated sentinel scratch)
            {
                base::JsonReader r(hs.view());
                ASSERT_TRUE(r.begin_object()) << lay.name << " len=" << len;
                bool first = true;
                base::StrView key{};
                base::usize key_start = 999;
                base::String scratch(base::StrView(heap_sentinel.data(), heap_sentinel.size()));
                const char *const scratch_ptr = scratch.data();

                ASSERT_TRUE(r.next_object_key_view_with_offset(first, key, key_start, scratch)) << lay.name << " len=" << len;
                EXPECT_EQ(to_std_sv(key), k1);
                EXPECT_EQ(key_start, lay.off1);
                EXPECT_TRUE(is_zero_copy_in(key, hs.view()));
                EXPECT_EQ(key.data(), hs.view().data() + key_start);
                EXPECT_EQ(to_std_sv(scratch.view()), heap_sentinel);
                EXPECT_EQ(scratch.data(), scratch_ptr);
                int v1 = 0;
                ASSERT_TRUE(r.read_int(v1) && v1 == 1);

                ASSERT_TRUE(r.next_object_key_view_with_offset(first, key, key_start, scratch)) << lay.name << " len=" << len;
                EXPECT_EQ(to_std_sv(key), k2);
                EXPECT_EQ(key_start, lay.off2);
                EXPECT_TRUE(is_zero_copy_in(key, hs.view()));
                EXPECT_EQ(key.data(), hs.view().data() + key_start);
                EXPECT_EQ(to_std_sv(scratch.view()), heap_sentinel);
                EXPECT_EQ(scratch.data(), scratch_ptr);
                int v2 = 0;
                ASSERT_TRUE(r.read_int(v2) && v2 == 2);

                EXPECT_FALSE(r.next_object_key_view_with_offset(first, key, key_start, scratch));
                EXPECT_FALSE(r.has_error());
                EXPECT_EQ(key_start, base::usize{0});
                EXPECT_EQ(to_std_sv(scratch.view()), heap_sentinel);
                EXPECT_EQ(scratch.data(), scratch_ptr);
                EXPECT_TRUE(r.expect_eof());
            }
        }
    }

    // Valid multibyte UTF-8 object keys remain zero-copy with scratch untouched.
    {
        const std::string json = "{\"caf\xC3\xA9\":1,\"\xE2\x82\xAC\xE4\xB8\xAD\xF0\x9D\x84\x9E\":2}";
        const HeapSlice hs(json);
        base::JsonReader r(hs.view());
        ASSERT_TRUE(r.begin_object());
        bool first = true;
        base::StrView k{};
        base::usize key_start = 0;
        base::String scratch("SENTINEL");

        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, key_start, scratch));
        EXPECT_EQ(to_std_sv(k), "caf\xC3\xA9");
        EXPECT_EQ(key_start, base::usize{2});
        EXPECT_TRUE(is_zero_copy_in(k, hs.view()));
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        ASSERT_TRUE(r.skip_value());

        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, key_start, scratch));
        EXPECT_EQ(to_std_sv(k), "\xE2\x82\xAC\xE4\xB8\xAD\xF0\x9D\x84\x9E");
        EXPECT_EQ(key_start, base::usize{12});
        EXPECT_TRUE(is_zero_copy_in(k, hs.view()));
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        ASSERT_TRUE(r.skip_value());

        EXPECT_FALSE(r.next_object_key_view_with_offset(first, k, key_start, scratch));
        EXPECT_FALSE(r.has_error());
        EXPECT_EQ(key_start, base::usize{0});
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        EXPECT_TRUE(r.expect_eof());
    }

    // Empty objects across whitespace layouts.
    for (std::string_view empty_obj : {"{}", "{ }", "{\n}", "{  \n\t }"}) {
        const HeapSlice hs(empty_obj);
        base::JsonReader r(hs.view());
        ASSERT_TRUE(r.begin_object());
        bool first = true;
        base::StrView k("PRIOR");
        base::usize key_start = 123;
        base::String scratch("SENTINEL");
        EXPECT_FALSE(r.next_object_key_view_with_offset(first, k, key_start, scratch));
        EXPECT_FALSE(r.has_error());
        EXPECT_FALSE(first);
        EXPECT_EQ(key_start, base::usize{0});
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        EXPECT_TRUE(r.expect_eof());
    }
}

TEST(JsonV061ReaderViewTest, EscapedStringsAndMixedObjects) {
    // All standard escapes + \uXXXX + surrogate pairs + embedded NUL.
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"\"\\\"\"", "\""},
        {"\"\\\\\"", "\\"},
        {"\"\\/\"", "/"},
        {"\"\\b\\f\\n\\r\\t\"", "\b\f\n\r\t"},
        {"\"\\u0000\"", std::string(1, '\0')},
        {"\"\\u0041\\u007a\"", "Az"},
        {"\"\\u00e9\\u20AC\"", "\xC3\xA9\xE2\x82\xAC"},
        {"\"\\uD834\\uDD1E\"", "\xF0\x9D\x84\x9E"},
        {"\"\\uD83D\\uDE00\"", "\xF0\x9F\x98\x80"},
        {"\"prefix_0123456789_\\n_suffix\"", "prefix_0123456789_\n_suffix"},
        // > 512B escaped string exercising staging-buffer flush in unescape_string_tail.
        {"\"" + std::string(600, 'a') + "\\n" + std::string(600, 'b') + "\\uD834\\uDD1E\"",
         std::string(600, 'a') + "\n" + std::string(600, 'b') + "\xF0\x9D\x84\x9E"},
    };
    for (const auto &[raw, expected] : cases) {
        assert_read_string_parity(raw, {}, false, true);
        const HeapSlice hs(raw);
        base::JsonReader r(hs.view());
        base::StrView out{};
        base::String scratch("SENTINEL");
        ASSERT_TRUE(r.read_string_view(out, scratch)) << raw;
        EXPECT_EQ(to_std_sv(out), expected);
        EXPECT_EQ(out.data(), scratch.data());
        EXPECT_TRUE(r.expect_eof());
    }

    // Escapes at every prefix length 0..66 (crossing 8B/16B/32B/64B SWAR/SIMD boundaries).
    for (base::usize pfx = 0; pfx <= 66; ++pfx) {
        const std::string head = make_ascii_pattern(pfx);
        const std::string raw = "\"" + head + "\\t" + "end\"";
        assert_read_string_parity(raw, {}, false, true);
    }

    // Mixed unescaped + escaped keys in the SAME object reusing ONE shared scratch String.
    {
        const std::string long_esc_body = std::string(600, 'x') + "\\n" + std::string(40, 'y');
        const std::string long_esc_expected = std::string(600, 'x') + "\n" + std::string(40, 'y');
        const std::string json = "{\"plain1\":\"v1\","
                                 "\"esc\\n1\":\"a\\tb\","
                                 "\"plain2_long_unescaped_key_0123456789\":\"plain_long_value_0123456789\","
                                 "\"" +
                                 long_esc_body +
                                 "\":42,"
                                 "\"after_heap_scratch\":\"v_after\","
                                 "\"\\uD834\\uDD1E\":\"\\u0041\","
                                 "\"tail_plain\":\"z\"}";

        assert_object_loop_parity(json);

        const HeapSlice hs(json);
        base::JsonReader r(hs.view());
        ASSERT_TRUE(r.begin_object());
        bool first = true;
        base::StrView k{};
        base::StrView v{};
        base::usize ks = 0;
        base::String scratch("SENTINEL");

        // 1. plain1 -> zero-copy, scratch untouched.
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), "plain1");
        EXPECT_TRUE(is_zero_copy_in(k, hs.view()));
        EXPECT_EQ(k.data(), hs.view().data() + ks);
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        ASSERT_TRUE(r.read_string_view(v, scratch));
        EXPECT_EQ(to_std_sv(v), "v1");
        EXPECT_TRUE(is_zero_copy_in(v, hs.view()));
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");

        // 2. esc\n1 -> points into scratch; value a\tb -> points into scratch.
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), "esc\n1");
        EXPECT_EQ(k.data(), scratch.data());
        EXPECT_EQ(hs.view()[ks], 'e');
        ASSERT_TRUE(r.read_string_view(v, scratch));
        EXPECT_EQ(to_std_sv(v), "a\tb");
        EXPECT_EQ(v.data(), scratch.data());

        // 3. Long unescaped key & value -> zero-copy, scratch still holds "a\tb".
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), "plain2_long_unescaped_key_0123456789");
        EXPECT_TRUE(is_zero_copy_in(k, hs.view()));
        EXPECT_EQ(k.data(), hs.view().data() + ks);
        EXPECT_EQ(to_std_sv(scratch.view()), "a\tb");
        ASSERT_TRUE(r.read_string_view(v, scratch));
        EXPECT_EQ(to_std_sv(v), "plain_long_value_0123456789");
        EXPECT_TRUE(is_zero_copy_in(v, hs.view()));
        EXPECT_EQ(to_std_sv(scratch.view()), "a\tb");

        // 4. Long (>512B) escaped key -> forces heap allocation in scratch.
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), long_esc_expected);
        EXPECT_EQ(k.data(), scratch.data());
        int iv = 0;
        ASSERT_TRUE(r.read_int(iv) && iv == 42);
        const char *const heap_ptr = scratch.data();

        // 5. Unescaped key & value AFTER scratch became heap-allocated -> zero-copy, scratch untouched!
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), "after_heap_scratch");
        EXPECT_TRUE(is_zero_copy_in(k, hs.view()));
        EXPECT_EQ(scratch.data(), heap_ptr);
        EXPECT_EQ(to_std_sv(scratch.view()), long_esc_expected);
        ASSERT_TRUE(r.read_string_view(v, scratch));
        EXPECT_EQ(to_std_sv(v), "v_after");
        EXPECT_TRUE(is_zero_copy_in(v, hs.view()));
        EXPECT_EQ(scratch.data(), heap_ptr);

        // 6. Surrogate-pair escaped key & \u0041 value -> point into scratch.
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), "\xF0\x9D\x84\x9E");
        EXPECT_EQ(k.data(), scratch.data());
        EXPECT_EQ(hs.view()[ks], '\\');
        ASSERT_TRUE(r.read_string_view(v, scratch));
        EXPECT_EQ(to_std_sv(v), "A");
        EXPECT_EQ(v.data(), scratch.data());

        // 7. Final unescaped key & value near EOF -> zero-copy, scratch still holds "A".
        ASSERT_TRUE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(to_std_sv(k), "tail_plain");
        EXPECT_TRUE(is_zero_copy_in(k, hs.view()));
        EXPECT_EQ(to_std_sv(scratch.view()), "A");
        ASSERT_TRUE(r.read_string_view(v, scratch));
        EXPECT_EQ(to_std_sv(v), "z");
        EXPECT_TRUE(is_zero_copy_in(v, hs.view()));
        EXPECT_EQ(to_std_sv(scratch.view()), "A");

        EXPECT_FALSE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_FALSE(r.has_error());
        EXPECT_EQ(ks, base::usize{0});
        EXPECT_TRUE(r.expect_eof());
    }
}

TEST(JsonV061ReaderViewTest, ParityOnInvalidUtf8ControlCharsEscapesAndObjectErrors) {
    // Invalid UTF-8 sequences with validate_utf8 = true (reject) and false (accept zero-copy).
    const std::vector<std::string> bad_utf8_payloads = {
        "\x80",
        "\xC0\xAF",             // overlong '/'
        "\xE0\x80\xAF",         // overlong 3B
        "\xED\xA0\x80",         // UTF-16 high surrogate in raw UTF-8
        "\xF4\x90\x80\x80",     // > U+10FFFF
        "\xC3",                 // truncated 2B
        "\xE2\x82",             // truncated 3B
        "\xF0\x9D\x84",         // truncated 4B
        "0123456789abcdef\xFF", // invalid byte past 16B window
    };
    for (const std::string &bad : bad_utf8_payloads) {
        const std::string str_json = "\"" + bad + "\"";
        const std::string obj_json = "{\"" + bad + "\":1}";

        // validate_utf8 = true: must fail identically; scratch stays untouched on unescaped string!
        assert_read_string_parity(str_json, {.validate_utf8 = true});
        assert_object_loop_parity(obj_json, {.validate_utf8 = true});
        {
            const HeapSlice hs(str_json);
            base::JsonReader r(hs.view(), {.validate_utf8 = true});
            base::StrView out{};
            base::String scratch("SENTINEL");
            EXPECT_FALSE(r.read_string_view(out, scratch));
            EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidUtf8);
            EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        }

        // validate_utf8 = false: must succeed zero-copy identically; scratch stays untouched!
        assert_read_string_parity(str_json, {.validate_utf8 = false}, true, false);
        assert_object_loop_parity(obj_json, {.validate_utf8 = false});

        // Invalid UTF-8 AFTER an escape sequence.
        const std::string esc_bad = "\"a\\n" + bad + "\"";
        assert_read_string_parity(esc_bad, {.validate_utf8 = true});
        assert_read_string_parity(esc_bad, {.validate_utf8 = false}, false, true);
    }

    // Control characters < 0x20 at every offset 0..40 (both fast-path window and beyond, padded and exact).
    for (int ch = 0; ch < 0x20; ++ch) {
        for (base::usize pos : {base::usize{0}, base::usize{1}, base::usize{7}, base::usize{8}, base::usize{15}, base::usize{16},
                                base::usize{31}, base::usize{32}, base::usize{40}}) {
            std::string raw = "\"" + make_ascii_pattern(pos) + std::string(1, static_cast<char>(ch)) + "tail\"";
            assert_read_string_parity(raw);
            assert_read_string_parity(raw + "                    ");
            assert_object_loop_parity("{" + raw + ":1}                    ");
        }
    }

    // Invalid escapes and surrogates.
    const std::vector<std::string> bad_escapes = {
        "\"\\a\"",
        "\"\\x20\"",
        "\"\\1\"",
        "\"\\",
        "\"\\u\"",
        "\"\\u123\"",
        "\"\\u123G\"",
        "\"\\uD800\"",
        "\"\\uD800\\n\"",
        "\"\\uD800\\u0041\"",
        "\"\\uD800\\uD800\"",
        "\"\\uD800\\uDC\"",
        "\"\\uDC00\"",
        "\"0123456789abcdef\\q\"",
    };
    for (const std::string &bad : bad_escapes) {
        assert_read_string_parity(bad);
        assert_read_string_parity(bad + "                    ");
        assert_object_loop_parity("{" + bad + ":1}                    ");
    }

    // Non-string tokens and empty/whitespace-only inputs for read_string_view.
    const std::vector<std::string> bad_strings = {
        "", " ", "   \n\t", "123", "null", "true", "{}", "[]", "\x01\"a\"", "\"unterminated", "\"unterminated_0123456789abcdef",
    };
    for (const std::string &bad : bad_strings) {
        assert_read_string_parity(bad);
    }

    // Object syntax errors (missing colon, trailing comma, missing comma, bad key, leading control char, padded & exact).
    const std::vector<std::string> bad_objects = {
        "{",
        "{ ",
        "{   ",
        "{\"a\"",
        "{\"a\" ",
        "{\"a\" 1}",
        "{\"a\"1}",
        "{\"a\"}",
        "{\"a\":1,}",
        "{\"a\":1, }",
        "{\"a\":1,}                    ",
        "{\"a\":1, }                    ",
        "{\"a\":1,",
        "{\"a\":1, ",
        "{\"a\":1 \"b\":2}",
        "{\"a\":1\"b\":2}",
        "{\"a\":1 \"b\":2}                    ",
        "{\"a\":1\"b\":2}                    ",
        "{1:2}",
        "{1:2}                    ",
        "{,}",
        "{,}                    ",
        "{\"a\":1,1:2}                    ",
        "{\x01\"a\":1}                    ",
        "{\"a\":1,\x01\"b\":2}                    ",
        "{\"0123456789abcdef\" 1}",
        "{\"0123456789abcdef\"",
        "{\"esc\\n\" 1}",
        "{\"esc\\n\"",
    };
    for (const std::string &bad : bad_objects) {
        assert_object_loop_parity(bad);
    }
}

TEST(JsonV061ReaderViewTest, TruncationParityAtEveryByteOffset) {
    const std::vector<std::string> docs = {
        "{\"a\":1,\"bc\":\"de\",\"long_key_0123456789\":\"long_val_0123456789\",\"esc\\n\\u0041\":\"\\uD834\\uDD1E\",\"caf\xC3\xA9\":true}",
        "{ \"k1\": \"v1\", \"k2\": \"v\\n2\", \"k3\" : 3 }",
        "{\n  \"alpha\" : \"one\",\n  \"beta_0123456789_long\" : \"two\",\n  \"gamma\\t\" : [1, 2]\n}",
    };

    for (const std::string &doc : docs) {
        for (base::usize cut = 0; cut <= doc.size(); ++cut) {
            assert_object_loop_parity(doc.substr(0, cut));
        }
    }

    const std::vector<std::string> str_docs = {
        "\"short\"",
        " \"spaced_short\"",
        "\"exact_15_chars_\"",
        "\"exact_16_chars__\"",
        "\"0123456789abcdef\\n\\uD834\\uDD1E\xF0\x9D\x84\x9E_tail\"",
    };
    for (const std::string &doc : str_docs) {
        for (base::usize cut = 0; cut <= doc.size(); ++cut) {
            assert_read_string_parity(doc.substr(0, cut));
        }
    }
}

TEST(JsonV061ReaderViewTest, ExactInteriorWindowBoundariesAndPreExistingError) {
    // Exercise exact remaining-byte thresholds (15..22 bytes) around 17B / 18B / 19B fast-path guards under ASan.
    for (base::usize klen = 0; klen <= 18; ++klen) {
        const std::string k = make_ascii_pattern(klen);
        for (base::usize pad = 0; pad <= 8; ++pad) {
            const std::string sp(pad, ' ');
            assert_read_string_parity("\"" + k + "\"" + sp, {}, true, false);
            assert_read_string_parity(" \"" + k + "\"" + sp, {}, true, false);
            assert_object_loop_parity("{\"" + k + "\":1}" + sp);
            assert_object_loop_parity("{ \"" + k + "\":1}" + sp);
            assert_object_loop_parity("{\"x\":0,\"" + k + "\":1}" + sp);
            assert_object_loop_parity("{\"x\":0, \"" + k + "\":1}" + sp);
        }
    }

    // Default-constructed empty StrView{} (nullptr data, 0 size) must never dereference nullptr.
    {
        base::JsonReader r(base::StrView{});
        base::StrView out{};
        base::String scratch("SENTINEL");
        EXPECT_FALSE(r.read_string_view(out, scratch));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::UnexpectedEof);
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
    }
    {
        base::JsonReader r(base::StrView{});
        bool first = true;
        base::StrView k{};
        base::usize ks = 42;
        base::String scratch("SENTINEL");
        EXPECT_FALSE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::UnexpectedEof);
        EXPECT_EQ(ks, base::usize{0});
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
    }

    // Pre-existing error: all three methods immediately return false, preserve error, zero key_start, leave scratch untouched.
    {
        const HeapSlice hs("{\"a\":\"b\"}                    ");
        base::JsonReader r(hs.view());
        r.fail(base::JsonErrorCode::ConstraintViolated, 3, "prior");

        base::StrView out{};
        base::String scratch("SENTINEL");
        EXPECT_FALSE(r.read_string_view(out, scratch));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(r.error().offset, base::usize{3});
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");

        bool first = true;
        EXPECT_FALSE(r.next_object_key_view(first, out, scratch));
        EXPECT_TRUE(first);
        EXPECT_EQ(r.error().code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");

        base::usize ks = 99;
        EXPECT_FALSE(r.next_object_key_view_with_offset(first, out, ks, scratch));
        EXPECT_TRUE(first);
        EXPECT_EQ(ks, base::usize{0});
        EXPECT_EQ(r.error().code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
    }

    // Depth tracking: nested objects close properly through fast path and restore depth_ so sibling nesting obeys max_depth.
    {
        const std::string json = "{\"a\":{\"b\":1},\"c\":{\"d\":2}}                    ";
        const HeapSlice hs(json);
        base::JsonReader r(hs.view(), {.max_depth = 2});
        ASSERT_TRUE(r.begin_object());
        bool f1 = true;
        base::StrView k1{};
        base::String scratch("SENTINEL");
        int count = 0;
        while (r.next_object_key_view(f1, k1, scratch)) {
            ASSERT_TRUE(r.begin_object());
            bool f2 = true;
            base::StrView k2{};
            ASSERT_TRUE(r.next_object_key_view(f2, k2, scratch));
            int v = 0;
            ASSERT_TRUE(r.read_int(v));
            EXPECT_FALSE(r.next_object_key_view(f2, k2, scratch));
            EXPECT_FALSE(r.has_error());
            ++count;
        }
        EXPECT_FALSE(r.has_error());
        EXPECT_EQ(count, 2);
        EXPECT_EQ(to_std_sv(scratch.view()), "SENTINEL");
        EXPECT_TRUE(r.expect_eof());
    }
}

} // namespace
