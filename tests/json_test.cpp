#include <base/json.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <base/vec.h>
#include <gtest/gtest.h>

namespace {

static_assert(sizeof(base::Json) == 32 && alignof(base::Json) == 8);
static_assert(sizeof(base::JsonArray) == 24 && alignof(base::JsonArray) == 8);
static_assert(sizeof(base::JsonObject) == 24 && alignof(base::JsonObject) == 8);
static_assert(!base::is_base_of_v<base::Vec<base::Json>, base::JsonArray>);
static_assert(base::TriviallyRelocatable<base::Json>);
static_assert(base::TriviallyRelocatable<base::JsonArray>);
static_assert(base::TriviallyRelocatable<base::JsonObject>);
static_assert(base::TriviallyRelocatable<base::Pair<base::String, base::Json>>);
static_assert(!base::TriviallyRelocatable<base::JsonWriter>);
static_assert(base::is_copy_assignable_v<base::Json> && base::is_nothrow_move_assignable_v<base::Json>);
static_assert(base::is_copy_assignable_v<base::JsonArray> && base::is_nothrow_move_assignable_v<base::JsonArray>);
static_assert(base::is_copy_assignable_v<base::JsonObject> && base::is_nothrow_move_assignable_v<base::JsonObject>);
static_assert(!base::is_constructible_v<base::JsonObject, bool>);

// Pointer types must never implicitly convert to Json(bool), and character types must never convert to Int/Uint.
static_assert(!base::is_constructible_v<base::Json, int *>);
static_assert(!base::is_constructible_v<base::Json, void *>);
static_assert(!base::is_constructible_v<base::Json, const void *>);
static_assert(!base::is_constructible_v<base::Json, char>);
static_assert(!base::is_constructible_v<base::Json, const char>);
static_assert(!base::is_constructible_v<base::Json, char &>);
static_assert(!base::is_constructible_v<base::Json, wchar_t>);
static_assert(!base::is_constructible_v<base::Json, char8_t>);
static_assert(!base::is_constructible_v<base::Json, char16_t>);
static_assert(!base::is_constructible_v<base::Json, char32_t>);
static_assert(base::is_constructible_v<base::Json, base::i8>);
static_assert(base::is_constructible_v<base::Json, base::u8>);
static_assert(base::is_constructible_v<base::Json, bool>);
static_assert(base::is_constructible_v<base::Json, base::nullptr_t>);
static_assert(base::is_constructible_v<base::Json, const char *>);

// Const Json has no operator[](StrView) sentinel; callers use find() or contains().
template <class T>
concept HasConstLiteralSubscript = requires(const T &j) { j["k"]; };
template <class T>
concept HasConstStrViewSubscript = requires(const T &j, base::StrView k) { j[k]; };
template <class T>
concept HasConstIndexSubscript = requires(const T &j, base::usize i) { j[i]; };
static_assert(!HasConstLiteralSubscript<base::Json>);
static_assert(!HasConstStrViewSubscript<base::Json>);
static_assert(HasConstIndexSubscript<base::Json>);

// --- UTF-8 validation and repair ---

TEST(JsonUtf8Test, ValidSequences) {
    EXPECT_TRUE(base::is_valid_utf8(""));
    EXPECT_TRUE(base::is_valid_utf8("hello world 0123456789"));
    EXPECT_TRUE(base::is_valid_utf8(base::StrView("a\0b", 3)));
    // 2-byte bounds: U+0080 and U+07FF
    EXPECT_TRUE(base::is_valid_utf8("\xC2\x80\xDF\xBF"));
    // 3-byte bounds: U+0800, U+D7FF, U+E000, U+FFFF
    EXPECT_TRUE(base::is_valid_utf8("\xE0\xA0\x80\xED\x9F\xBF\xEE\x80\x80\xEF\xBF\xBF"));
    // 4-byte bounds: U+10000, U+1F600, U+10FFFF
    EXPECT_TRUE(base::is_valid_utf8("\xF0\x90\x80\x80\xF0\x9F\x98\x80\xF4\x8F\xBF\xBF"));
}

TEST(JsonUtf8Test, RejectsInvalidSequences) {
    // Overlong encodings
    EXPECT_FALSE(base::is_valid_utf8("\xC0\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xC1\xBF"));
    EXPECT_FALSE(base::is_valid_utf8("\xE0\x80\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xE0\x9F\xBF"));
    EXPECT_FALSE(base::is_valid_utf8("\xF0\x80\x80\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xF0\x8F\xBF\xBF"));
    // UTF-16 surrogates U+D800..U+DFFF
    EXPECT_FALSE(base::is_valid_utf8("\xED\xA0\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xED\xB0\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xED\xBF\xBF"));
    // Beyond U+10FFFF
    EXPECT_FALSE(base::is_valid_utf8("\xF4\x90\x80\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xF5\x80\x80\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xFE"));
    EXPECT_FALSE(base::is_valid_utf8("\xFF"));
    // Lone continuation and truncated sequences
    EXPECT_FALSE(base::is_valid_utf8("\x80"));
    EXPECT_FALSE(base::is_valid_utf8("\xBF"));
    EXPECT_FALSE(base::is_valid_utf8("\xC2"));
    EXPECT_FALSE(base::is_valid_utf8("\xE2\x82"));
    EXPECT_FALSE(base::is_valid_utf8("\xF0\x9F\x98"));
}

TEST(JsonUtf8Test, RepairMaximalSubparts) {
    const base::StrView rep = "\xEF\xBF\xBD";

    EXPECT_EQ(base::repair_utf8("pure ascii"), "pure ascii");
    EXPECT_EQ(base::repair_utf8("\xC3\xA9\xF0\x9F\x98\x80"), "\xC3\xA9\xF0\x9F\x98\x80");
    EXPECT_EQ(base::repair_utf8("a\xFF"
                                "b"),
              base::String("a") + rep + "b");
    // Two lone continuations -> two separate U+FFFD replacements.
    EXPECT_EQ(base::repair_utf8("\x80\x80"), base::String(rep) + rep);
    // Overlong 3-byte E0 80 AF -> 3 single-byte maximal subparts.
    EXPECT_EQ(base::repair_utf8("\xE0\x80\xAF"), base::String(rep) + rep + rep);
    // Surrogate ED A0 80 -> 3 single-byte maximal subparts.
    EXPECT_EQ(base::repair_utf8("\xED\xA0\x80"), base::String(rep) + rep + rep);
    // Truncated 3-byte E2 82 -> single maximal subpart of length 2.
    EXPECT_EQ(base::repair_utf8("\xE2\x82"), rep);
    EXPECT_EQ(base::repair_utf8("\xE2\x82X"), base::String(rep) + "X");
    // Truncated 4-byte F0 9F 98 -> single maximal subpart of length 3.
    EXPECT_EQ(base::repair_utf8("\xF0\x9F\x98"), rep);
    // Truncated 4-byte F0 9F followed by valid U+00E9 -> one U+FFFD + U+00E9.
    EXPECT_EQ(base::repair_utf8("\xF0\x9F\xC3\xA9"), base::String(rep) + "\xC3\xA9");
    EXPECT_TRUE(base::is_valid_utf8(base::repair_utf8("\xF0\x9F\x80\xFF\xED\xA0\x80\xE2\x82"
                                                      "ok")));
}

// --- Error diagnostics ---

TEST(JsonErrorTest, FormatDiagnosticsMultilineAndEdgeCases) {
    const base::StrView doc = "{\n  \"a\": [1, 2, ]\n}";
    auto parsed = base::parse_json(doc);
    ASSERT_FALSE(parsed.has_value());
    const base::JsonError &err = parsed.error();
    EXPECT_TRUE(static_cast<bool>(err));
    EXPECT_EQ(err.code, base::JsonErrorCode::UnexpectedChar);
    EXPECT_EQ(err.offset, 16u);

    const base::String formatted = base::format_json_error(err, doc);
    EXPECT_EQ(formatted, "2:15: UnexpectedChar: trailing comma in array\n  \"a\": [1, 2, ]\n              ^");

    // CRLF line endings strip trailing '\r' from rendered source line.
    const base::StrView crlf = "{\r\n\t\"k\": 01\r\n}";
    auto crlf_res = base::parse_json(crlf);
    ASSERT_FALSE(crlf_res.has_value());
    EXPECT_EQ(crlf_res.error().code, base::JsonErrorCode::InvalidNumber);
    const base::String crlf_fmt = base::format_json_error(crlf_res.error(), crlf);
    EXPECT_TRUE(crlf_fmt.starts_with("2:7: InvalidNumber:"));
    EXPECT_TRUE(crlf_fmt.contains("\n\t\"k\": 01\n\t     ^"));

    // Empty input and out-of-bounds offset clamping.
    const base::JsonError eof_err{base::JsonErrorCode::UnexpectedEof, 999, "empty"};
    const base::String eof_fmt = base::format_json_error(eof_err, "");
    EXPECT_EQ(eof_fmt, "1:1: UnexpectedEof: empty\n\n^");

    // First-error-wins on JsonReader.
    base::JsonReader r("123");
    EXPECT_FALSE(r.has_error());
    r.fail(base::JsonErrorCode::MissingKey, 1, "first");
    r.fail(base::JsonErrorCode::UnknownKey, 2, "second");
    EXPECT_EQ(r.error().code, base::JsonErrorCode::MissingKey);
    EXPECT_EQ(r.error().offset, 1u);
    EXPECT_EQ(r.error().detail, "first");

    // Very long line (> 160 chars) clips with ellipsis and aligns caret.
    base::String long_line(220, ' ');
    long_line.append("01");
    auto long_res = base::parse_json(long_line);
    ASSERT_FALSE(long_res.has_value());
    const base::String long_fmt = base::format_json_error(long_res.error(), long_line);
    EXPECT_TRUE(long_fmt.starts_with("1:221: InvalidNumber:"));
    EXPECT_TRUE(long_fmt.contains("..."));
    EXPECT_TRUE(long_fmt.ends_with("^"));
}

// --- Strict RFC 8259 JsonReader ---

TEST(JsonReaderTest, BomWhitespaceAndTrailingContent) {
    const base::StrView bom_ok = "\xEF\xBB\xBF {\"k\": 1} \r\n\t";
    auto ok = base::parse_json(bom_ok);
    ASSERT_TRUE(ok.has_value());
    EXPECT_EQ((*ok)["k"].as_i64(), 1);

    // Byte offset in errors reflects original input including 3-byte BOM.
    const base::StrView bom_err = "\xEF\xBB\xBF{\"k\":01}";
    auto err = base::parse_json(bom_err);
    ASSERT_FALSE(err.has_value());
    EXPECT_EQ(err.error().code, base::JsonErrorCode::InvalidNumber);
    EXPECT_EQ(err.error().offset, 8u);

    // allow_bom = false rejects leading BOM at offset 0.
    base::JsonReadOptions no_bom;
    no_bom.allow_bom = false;
    auto rejected = base::parse_json(bom_ok, no_bom);
    ASSERT_FALSE(rejected.has_value());
    EXPECT_EQ(rejected.error().offset, 0u);

    // Double BOM only strips one.
    auto double_bom = base::parse_json("\xEF\xBB\xBF\xEF\xBB\xBF{}");
    ASSERT_FALSE(double_bom.has_value());
    EXPECT_EQ(double_bom.error().offset, 3u);

    // BOM-only input is EOF at offset 3.
    base::JsonReader bom_only("\xEF\xBB\xBF");
    EXPECT_TRUE(bom_only.at_end());
    EXPECT_EQ(bom_only.peek(), base::JsonToken::Eof);
    EXPECT_EQ(bom_only.offset(), 3u);

    // Non-RFC-8259 whitespace (\v, \f, NBSP) is rejected.
    EXPECT_FALSE(base::parse_json("\v1").has_value());
    EXPECT_FALSE(base::parse_json("\f1").has_value());
    EXPECT_FALSE(base::parse_json("\xC2\xA0"
                                  "1")
                     .has_value());

    // Trailing content is rejected.
    for (base::StrView bad : {"1 2", "{}[]", "truefalse", "null 0", "\"a\"\"b\""}) {
        auto res = base::parse_json(bad);
        ASSERT_FALSE(res.has_value()) << bad.data();
        EXPECT_EQ(res.error().code, base::JsonErrorCode::TrailingContent) << bad.data();
    }
}

TEST(JsonReaderTest, ScalarsNullBoolAndNumbers) {
    // Null and bool.
    {
        base::JsonReader r("  null  true  false ");
        EXPECT_EQ(r.peek(), base::JsonToken::Null);
        EXPECT_TRUE(r.read_null());
        EXPECT_EQ(r.peek(), base::JsonToken::Bool);
        bool b = false;
        EXPECT_TRUE(r.read_bool(b));
        EXPECT_TRUE(b);
        EXPECT_TRUE(r.read_bool(b));
        EXPECT_FALSE(b);
        EXPECT_TRUE(r.expect_eof());
    }
    {
        base::JsonReader r("123");
        EXPECT_FALSE(r.read_null());
        EXPECT_EQ(r.error().code, base::JsonErrorCode::ExpectedNull);
    }
    {
        base::JsonReader r("\"true\"");
        bool b = false;
        EXPECT_FALSE(r.read_bool(b));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::ExpectedBool);
    }
    {
        base::JsonReader r("nul");
        EXPECT_FALSE(r.read_null());
        EXPECT_EQ(r.error().code, base::JsonErrorCode::UnexpectedEof);
    }
    {
        base::JsonReader r("nope");
        EXPECT_FALSE(r.read_null());
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidSyntax);
    }

    // Integer limits.
    {
        base::JsonReader r("-9223372036854775808 9223372036854775807 18446744073709551615 -2147483648 2147483647 -0");
        base::i64 i_min = 0, i_max = 0, neg_zero = 1;
        base::u64 u_max = 0;
        int n_min = 0, n_max = 0;
        EXPECT_TRUE(r.read_i64(i_min));
        EXPECT_TRUE(r.read_i64(i_max));
        EXPECT_TRUE(r.read_u64(u_max));
        EXPECT_TRUE(r.read_int(n_min));
        EXPECT_TRUE(r.read_int(n_max));
        EXPECT_TRUE(r.read_i64(neg_zero));
        EXPECT_TRUE(r.expect_eof());
        EXPECT_EQ(i_min, std::numeric_limits<base::i64>::min());
        EXPECT_EQ(i_max, std::numeric_limits<base::i64>::max());
        EXPECT_EQ(u_max, std::numeric_limits<base::u64>::max());
        EXPECT_EQ(n_min, std::numeric_limits<int>::min());
        EXPECT_EQ(n_max, std::numeric_limits<int>::max());
        EXPECT_EQ(neg_zero, 0);
    }

    // Integer fractional/exponent rejection and range errors.
    for (base::StrView non_int : {"1.0", "1.5", "1e2", "0e0", "-0.0"}) {
        base::JsonReader ri(non_int);
        base::i64 iv = 0;
        EXPECT_FALSE(ri.read_i64(iv));
        EXPECT_EQ(ri.error().code, base::JsonErrorCode::ExpectedInt);

        base::JsonReader ru(non_int);
        base::u64 uv = 0;
        EXPECT_FALSE(ru.read_u64(uv));
        EXPECT_EQ(ru.error().code, base::JsonErrorCode::ExpectedInt);

        base::JsonReader rn(non_int);
        int nv = 0;
        EXPECT_FALSE(rn.read_int(nv));
        EXPECT_EQ(rn.error().code, base::JsonErrorCode::ExpectedInt);
    }

    {
        base::JsonReader r("9223372036854775808");
        base::i64 v = 0;
        EXPECT_FALSE(r.read_i64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    {
        base::JsonReader r("-9223372036854775809");
        base::i64 v = 0;
        EXPECT_FALSE(r.read_i64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    {
        base::JsonReader r("-1");
        base::u64 v = 0;
        EXPECT_FALSE(r.read_u64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    {
        base::JsonReader r("18446744073709551616");
        base::u64 v = 0;
        EXPECT_FALSE(r.read_u64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    {
        base::JsonReader r("2147483648");
        int v = 0;
        EXPECT_FALSE(r.read_int(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    {
        base::JsonReader r("-2147483649");
        int v = 0;
        EXPECT_FALSE(r.read_int(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }

    // Floating-point exact values, sign bit, underflow, and overflow.
    {
        base::JsonReader r("-0.0 0.30000000000000004 1.7976931348623157e+308 5e-324 1e-400 -1e-400 0e999999");
        base::f64 a = 0, b = 0, c = 0, d = 0, e = 1, f = 1, g = 1;
        EXPECT_TRUE(r.read_f64(a));
        EXPECT_TRUE(r.read_f64(b));
        EXPECT_TRUE(r.read_f64(c));
        EXPECT_TRUE(r.read_f64(d));
        EXPECT_TRUE(r.read_f64(e));
        EXPECT_TRUE(r.read_f64(f));
        EXPECT_TRUE(r.read_f64(g));
        EXPECT_TRUE(r.expect_eof());
        EXPECT_EQ(a, 0.0);
        EXPECT_TRUE(std::signbit(a));
        EXPECT_EQ(b, 0.1 + 0.2);
        EXPECT_EQ(c, std::numeric_limits<double>::max());
        EXPECT_EQ(d, std::numeric_limits<double>::denorm_min());
        EXPECT_EQ(e, 0.0);
        EXPECT_FALSE(std::signbit(e));
        EXPECT_EQ(f, 0.0);
        EXPECT_TRUE(std::signbit(f));
        EXPECT_EQ(g, 0.0);
    }

    for (base::StrView overflow : {"1e309", "-1e309", "1e999999999999999999999"}) {
        base::JsonReader r(overflow);
        base::f64 v = 0;
        EXPECT_FALSE(r.read_f64(v)) << overflow.data();
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange) << overflow.data();

        auto dom = base::parse_json(overflow);
        EXPECT_FALSE(dom.has_value());
        EXPECT_EQ(dom.error().code, base::JsonErrorCode::NumberOutOfRange);
    }

    // Strict RFC 8259 malformed numbers.
    for (base::StrView bad : {"+1",  "+0",  "01", "-01", "00",    ".5",   "-.5",   "1.",  "0.",   "1.e5",     "1e",       "1E",
                              "1e+", "1e-", "-",  "--1", "1.2.3", "0x10", "1_000", "NaN", "-NaN", "Infinity", "-Infinity"}) {
        base::JsonReader r(bad);
        base::f64 v = 0;
        EXPECT_FALSE(r.read_f64(v)) << bad.data();
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidNumber) << bad.data();

        auto dom = base::parse_json(bad);
        EXPECT_FALSE(dom.has_value()) << bad.data();
    }
}

TEST(JsonReaderTest, StringsEscapesSurrogatesAndUtf8) {
    // Fast escape-free path (short SSO and long heap) plus raw DEL (0x7F).
    {
        base::String long_raw(64, 'x');
        base::String input = base::String("\"") + long_raw + "\"";
        base::JsonReader r(input);
        base::String out;
        EXPECT_TRUE(r.read_string(out));
        EXPECT_EQ(out, long_raw);
        EXPECT_TRUE(r.expect_eof());
    }
    {
        base::JsonReader r("\"\x7F\"");
        base::String out;
        EXPECT_TRUE(r.read_string(out));
        EXPECT_EQ(out, "\x7F");
    }

    // All standard escapes + embedded NUL + BMP + surrogate pairs.
    {
        base::JsonReader r(R"("\"\\\/\b\f\n\r\t\u0000\u0041\u00e9\u4e2d\uD83D\uDE00\uD800\uDC00\uDBFF\uDFFF")");
        base::String out;
        EXPECT_TRUE(r.read_string(out));
        EXPECT_TRUE(r.expect_eof());
        const base::StrView expected("\"\\/\b\f\n\r\t\0A\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80\xF0\x90\x80\x80\xF4\x8F\xBF\xBF", 27);
        EXPECT_EQ(out.view(), expected);
    }

    // Unescaped control characters 0x00..0x1F rejected.
    for (int ch = 0; ch < 0x20; ++ch) {
        char raw[3] = {'"', static_cast<char>(ch), '"'};
        base::JsonReader r(base::StrView(raw, 3));
        base::String out;
        EXPECT_FALSE(r.read_string(out)) << ch;
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidString) << ch;
    }

    // Invalid escapes.
    for (base::StrView bad : {R"("\'")", R"("\a")", R"("\x41")", R"("\u123")", R"("\u123g")", R"("\uD83D\u123g")"}) {
        base::JsonReader r(bad);
        base::String out;
        EXPECT_FALSE(r.read_string(out)) << bad.data();
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidEscape) << bad.data();
    }

    // Lone / mismatched surrogates.
    for (base::StrView bad :
         {R"("\uD800")", R"("\uD83Dabc")", R"("\uD83D\n")", R"("\uD83D\uD83D")", R"("\uD83D\u0041")", R"("\uDC00")", R"("\uDFFF")"}) {
        base::JsonReader r(bad);
        base::String out;
        EXPECT_FALSE(r.read_string(out)) << bad.data();
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidSurrogate) << bad.data();
    }

    // Truncated string / escape at EOF.
    for (base::StrView bad : {"\"unterminated", "\"abc\\", "\"\\u12", "\"\\uD83D\\uDE"}) {
        base::JsonReader r(bad);
        base::String out;
        EXPECT_FALSE(r.read_string(out)) << bad.data();
        EXPECT_EQ(r.error().code, base::JsonErrorCode::UnexpectedEof) << bad.data();
    }

    // Raw invalid UTF-8 rejected by default, accepted when validate_utf8 = false.
    {
        const base::StrView bad_fast = "\"abc\xFF"
                                       "def\"";
        base::JsonReader r(bad_fast);
        base::String out;
        EXPECT_FALSE(r.read_string(out));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidUtf8);
        EXPECT_EQ(r.error().offset, 4u);

        base::JsonReadOptions lax;
        lax.validate_utf8 = false;
        base::JsonReader r2(bad_fast, lax);
        EXPECT_TRUE(r2.read_string(out));
        EXPECT_EQ(out.view(), base::StrView("abc\xFF"
                                            "def",
                                            7));
    }
    {
        const base::StrView bad_slow = "\"\\n\xED\xA0\x80\"";
        base::JsonReader r(bad_slow);
        base::String out;
        EXPECT_FALSE(r.read_string(out));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidUtf8);
    }
    {
        // Invalid UTF-8 before an escape, and control char after an escape.
        base::JsonReader r1("\"\xFF\\n\"");
        base::String out;
        EXPECT_FALSE(r1.read_string(out));
        EXPECT_EQ(r1.error().code, base::JsonErrorCode::InvalidUtf8);
        EXPECT_EQ(r1.error().offset, 1u);

        base::JsonReader r2("\"\\n\x01\"");
        EXPECT_FALSE(r2.read_string(out));
        EXPECT_EQ(r2.error().code, base::JsonErrorCode::InvalidString);
        EXPECT_EQ(r2.error().offset, 3u);
    }
}

TEST(JsonReaderTest, ContainersMaxDepthSkipAndRawSlice) {
    // Pull array + object streaming.
    {
        base::JsonReader r(R"({"nums":[10,20,30],"empty_arr":[],"empty_obj":{}})");
        ASSERT_TRUE(r.begin_object());
        base::String key;
        bool first_key = true;
        int seen_fields = 0;
        while (r.next_object_key(first_key, key)) {
            ++seen_fields;
            if (key == "nums") {
                ASSERT_TRUE(r.begin_array());
                bool first_elem = true;
                int sum = 0;
                while (r.next_array_elem(first_elem)) {
                    int v = 0;
                    ASSERT_TRUE(r.read_int(v));
                    sum += v;
                }
                EXPECT_FALSE(r.has_error());
                EXPECT_EQ(sum, 60);
            } else if (key == "empty_arr") {
                ASSERT_TRUE(r.begin_array());
                bool first_elem = true;
                EXPECT_FALSE(r.next_array_elem(first_elem));
                EXPECT_FALSE(r.has_error());
            } else if (key == "empty_obj") {
                ASSERT_TRUE(r.begin_object());
                bool first_inner = true;
                base::String inner_key;
                EXPECT_FALSE(r.next_object_key(first_inner, inner_key));
                EXPECT_FALSE(r.has_error());
            } else {
                FAIL() << "unexpected key: " << key.c_str();
            }
        }
        EXPECT_FALSE(r.has_error());
        EXPECT_EQ(seen_fields, 3);
        EXPECT_TRUE(r.expect_eof());
    }

    // Syntax errors in containers.
    for (base::StrView bad :
         {"[1,]", "[,1]", "[1,,2]", "[1 2]", "[1", "{\"a\":1,}", "{\"a\" 1}", "{1:2}", "{\"a\":1 \"b\":2}", "{\"a\":1"}) {
        EXPECT_FALSE(base::parse_json(bad).has_value()) << bad.data();
        base::JsonReader sr(bad);
        EXPECT_FALSE(sr.skip_value() && sr.expect_eof()) << bad.data();
    }

    // Max depth enforcement and sibling depth restoration.
    {
        base::JsonReadOptions d0;
        d0.max_depth = 0;
        EXPECT_TRUE(base::parse_json("42", d0).has_value());
        auto a0 = base::parse_json("[]", d0);
        ASSERT_FALSE(a0.has_value());
        EXPECT_EQ(a0.error().code, base::JsonErrorCode::DepthExceeded);
        auto o0 = base::parse_json("{}", d0);
        ASSERT_FALSE(o0.has_value());
        EXPECT_EQ(o0.error().code, base::JsonErrorCode::DepthExceeded);

        base::JsonReadOptions d2;
        d2.max_depth = 2;
        EXPECT_TRUE(base::parse_json(R"([[1], {"a": 2}, [3, 4]])", d2).has_value());
        auto too_deep = base::parse_json("[[[]]]", d2);
        ASSERT_FALSE(too_deep.has_value());
        EXPECT_EQ(too_deep.error().code, base::JsonErrorCode::DepthExceeded);

        base::JsonReader sr("[[[]]]", d2);
        EXPECT_FALSE(sr.skip_value());
        EXPECT_EQ(sr.error().code, base::JsonErrorCode::DepthExceeded);
    }

    // skip_value validates nested strings/numbers/surrogates.
    {
        base::JsonReader r(R"({"bad":"\uD800"})");
        EXPECT_FALSE(r.skip_value());
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidSurrogate);
    }
    {
        base::JsonReader r(R"([1, 01, 2])");
        EXPECT_FALSE(r.skip_value());
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidNumber);
    }

    // read_raw_value tagged-variant lookahead pattern.
    {
        const base::StrView doc = R"([  {"type":"note","pitch":60} ,  {"type":"rest","dur":4}  ])";
        base::JsonReader r(doc);
        ASSERT_TRUE(r.begin_array());
        bool first = true;
        base::Vec<base::StrView> slices;
        while (r.next_array_elem(first)) {
            base::StrView raw;
            ASSERT_TRUE(r.read_raw_value(raw));
            slices.push_back(raw);
        }
        EXPECT_FALSE(r.has_error());
        EXPECT_TRUE(r.expect_eof());
        ASSERT_EQ(slices.size(), 2u);
        EXPECT_EQ(slices[0], R"({"type":"note","pitch":60})");
        EXPECT_EQ(slices[1], R"({"type":"rest","dur":4})");

        // Re-parse captured raw slice.
        auto note = base::parse_json(slices[0]);
        ASSERT_TRUE(note.has_value());
        EXPECT_EQ((*note)["type"].as_str(), "note");
        EXPECT_EQ((*note)["pitch"].as_i64(), 60);
    }
}

// --- JsonWriter ---

TEST(JsonWriterTest, CompactPrettyAndNonOwningBuffer) {
    auto write_sample = [](base::JsonWriter &w) {
        w.begin_object();
        w.key("a");
        w.write_int(1);
        w.key("b");
        w.begin_array();
        w.write_int(2);
        w.write_int(3);
        w.end_array();
        w.key("empty_obj");
        w.begin_object();
        w.end_object();
        w.key("empty_arr");
        w.begin_array();
        w.end_array();
        w.end_object();
    };

    // Compact (indent = -1).
    {
        base::JsonWriter w;
        write_sample(w);
        EXPECT_EQ(w.view(), R"({"a":1,"b":[2,3],"empty_obj":{},"empty_arr":[]})");
        base::String out = w.take();
        EXPECT_EQ(out, R"({"a":1,"b":[2,3],"empty_obj":{},"empty_arr":[]})");
        EXPECT_TRUE(w.view().empty());
    }

    // Pretty indent = 0.
    {
        base::JsonWriter w({.indent = 0});
        write_sample(w);
        EXPECT_EQ(w.view(), "{\n\"a\": 1,\n\"b\": [\n2,\n3\n],\n\"empty_obj\": {},\n\"empty_arr\": []\n}");
    }

    // Pretty indent = 1.
    {
        base::JsonWriter w({.indent = 1});
        write_sample(w);
        EXPECT_EQ(w.view(), "{\n \"a\": 1,\n \"b\": [\n  2,\n  3\n ],\n \"empty_obj\": {},\n \"empty_arr\": []\n}");
    }

    // Pretty indent = 2.
    {
        base::JsonWriter w({.indent = 2});
        write_sample(w);
        EXPECT_EQ(w.view(), "{\n  \"a\": 1,\n  \"b\": [\n    2,\n    3\n  ],\n  \"empty_obj\": {},\n  \"empty_arr\": []\n}");
    }

    // Pretty indent = 4.
    {
        base::JsonWriter w({.indent = 4});
        write_sample(w);
        EXPECT_EQ(w.view(),
                  "{\n    \"a\": 1,\n    \"b\": [\n        2,\n        3\n    ],\n    \"empty_obj\": {},\n    \"empty_arr\": []\n}");
    }

    // Non-owning StrBuf target preserves existing prefix.
    {
        base::StrBuf buf;
        buf.append("data=");
        base::JsonWriter w(buf);
        w.begin_array();
        w.write_bool(true);
        w.write_null();
        w.end_array();
        EXPECT_EQ(buf.view(), "data=[true,null]");
        EXPECT_EQ(w.view(), "data=[true,null]");
        w.clear();
        EXPECT_TRUE(buf.empty());
    }

    // Move preserves owning pointer binding cleanly.
    {
        base::JsonWriter w1;
        w1.begin_array();
        w1.write_int(7);
        base::JsonWriter w2 = base::move(w1);
        w2.write_int(8);
        w2.end_array();
        EXPECT_EQ(w2.view(), "[7,8]");
    }
}

TEST(JsonWriterTest, EscapingUtf8RepairNumbersAndRaw) {
    // Control chars 0x00..0x1F + quotes + backslash + slash + DEL.
    {
        base::String all_ctrl;
        for (int c = 0; c < 0x20; ++c) all_ctrl.push_back(static_cast<char>(c));
        all_ctrl.append("\"\\/\x7F");

        base::JsonWriter w;
        w.write_string(all_ctrl);
        EXPECT_EQ(w.view(),
                  "\"\\u0000\\u0001\\u0002\\u0003\\u0004\\u0005\\u0006\\u0007\\b\\t\\n\\u000b\\f\\r\\u000e\\u000f"
                  "\\u0010\\u0011\\u0012\\u0013\\u0014\\u0015\\u0016\\u0017\\u0018\\u0019\\u001a\\u001b\\u001c\\u001d\\u001e\\u001f"
                  "\\\"\\\\/\x7F\"");

        // Verify round-trip through JsonReader.
        base::JsonReader r(w.view());
        base::String decoded;
        ASSERT_TRUE(r.read_string(decoded));
        EXPECT_EQ(decoded, all_ctrl);
    }

    // escape_slash and escape_del flags.
    {
        base::JsonWriter w({.escape_slash = true, .escape_del = true});
        w.write_string("a/b\x7F"
                       "c");
        EXPECT_EQ(w.view(), R"("a\/b\u007fc")");
    }

    // Default options repair invalid UTF-8 in both keys and values so output round-trips through parse_json.
    {
        const base::String dumped_scalar = base::dump_json(base::Json("\xFF"));
        EXPECT_EQ(dumped_scalar, "\"\xEF\xBF\xBD\"");
        EXPECT_TRUE(base::is_valid_utf8(dumped_scalar));
        auto roundtrip = base::parse_json(dumped_scalar);
        ASSERT_TRUE(roundtrip.has_value());
        EXPECT_EQ(roundtrip->as_str(), "\xEF\xBF\xBD");

        base::Json bad_obj = base::Json::object();
        bad_obj["k\xFF"] = "v\xE2\x82!";
        const base::String dumped_obj = base::dump_json(bad_obj);
        EXPECT_EQ(dumped_obj, "{\"k\xEF\xBF\xBD\":\"v\xEF\xBF\xBD!\"}");
        EXPECT_TRUE(base::is_valid_utf8(dumped_obj));
        auto rt_obj = base::parse_json(dumped_obj);
        ASSERT_TRUE(rt_obj.has_value());
        EXPECT_EQ((*rt_obj)["k\xEF\xBF\xBD"].as_str(), "v\xEF\xBF\xBD!");

        // Explicit repair_invalid_utf8 = false passes raw bytes through untouched.
        const base::String raw_out = base::dump_json(base::Json("a\xFF"
                                                                "b"),
                                                     {.repair_invalid_utf8 = false});
        EXPECT_EQ(raw_out.view(), base::StrView("\"a\xFF"
                                                "b\"",
                                                5));
        EXPECT_FALSE(base::is_valid_utf8(raw_out));
    }

    // Numbers: i64/u64 extremes, shortest float round-trip, NaN/Inf -> null.
    {
        base::JsonWriter w;
        w.begin_array();
        w.write_i64(std::numeric_limits<base::i64>::min());
        w.write_i64(std::numeric_limits<base::i64>::max());
        w.write_u64(std::numeric_limits<base::u64>::max());
        w.write_f64(0.1 + 0.2);
        w.write_f64(std::numeric_limits<double>::max());
        w.write_f64(std::numeric_limits<double>::denorm_min());
        w.write_f64(std::numeric_limits<double>::quiet_NaN());
        w.write_f64(std::numeric_limits<double>::infinity());
        w.write_f64(-std::numeric_limits<double>::infinity());
        w.end_array();

        EXPECT_EQ(w.view(), "[-9223372036854775808,9223372036854775807,18446744073709551615,"
                            "0.30000000000000004,1.7976931348623157e+308,5e-324,null,null,null]");

        // Verify float values round-trip bit-exactly.
        base::JsonReader r(w.view());
        ASSERT_TRUE(r.begin_array());
        bool first = true;
        base::i64 i0 = 0, i1 = 0;
        base::u64 u2 = 0;
        base::f64 f3 = 0, f4 = 0, f5 = 0;
        ASSERT_TRUE(r.next_array_elem(first) && r.read_i64(i0));
        ASSERT_TRUE(r.next_array_elem(first) && r.read_i64(i1));
        ASSERT_TRUE(r.next_array_elem(first) && r.read_u64(u2));
        ASSERT_TRUE(r.next_array_elem(first) && r.read_f64(f3));
        ASSERT_TRUE(r.next_array_elem(first) && r.read_f64(f4));
        ASSERT_TRUE(r.next_array_elem(first) && r.read_f64(f5));
        ASSERT_TRUE(r.next_array_elem(first) && r.read_null());
        ASSERT_TRUE(r.next_array_elem(first) && r.read_null());
        ASSERT_TRUE(r.next_array_elem(first) && r.read_null());
        EXPECT_FALSE(r.next_array_elem(first));
        EXPECT_FALSE(r.has_error());
        EXPECT_EQ(f3, 0.1 + 0.2);
        EXPECT_EQ(f4, std::numeric_limits<double>::max());
        EXPECT_EQ(f5, std::numeric_limits<double>::denorm_min());
    }

    // write_raw respects comma & indent state in arrays and objects.
    {
        base::JsonWriter w({.indent = 2});
        w.begin_object();
        w.key("first");
        w.write_raw("[1,2]");
        w.key("second");
        w.begin_array();
        w.write_raw("{\"x\":1}");
        w.write_raw("42");
        w.end_array();
        w.end_object();
        EXPECT_EQ(w.view(), "{\n  \"first\": [1,2],\n  \"second\": [\n    {\"x\":1},\n    42\n  ]\n}");
    }

    // Nesting beyond 32 inline SmallVec slots spills cleanly to heap.
    {
        base::JsonWriter w;
        for (int i = 0; i < 40; ++i) w.begin_array();
        w.write_int(99);
        for (int i = 0; i < 40; ++i) w.end_array();
        auto parsed = base::parse_json(w.view());
        ASSERT_TRUE(parsed.has_value());
        const base::Json *cur = &(*parsed);
        for (int i = 0; i < 40; ++i) {
            ASSERT_TRUE(cur->is_array());
            cur = &((*cur)[0]);
        }
        EXPECT_EQ(cur->as_i64(), 99);
    }

    // Self-aliasing write_string / write_raw / key when separator triggers reallocation.
    {
        auto pad_to_exact_cap = [](base::StrBuf &buf) {
            // Ensure heap buffer is filled right to capacity so the next pushed byte reallocates.
            if (buf.size() <= base::String::sso_capacity) {
                buf.append(base::String::sso_capacity + 1 - buf.size(), ' ');
            }
            const base::usize rem = buf.str().capacity() - buf.size();
            if (rem > 0) buf.append(rem, ' ');
            ASSERT_EQ(buf.size(), buf.str().capacity());
        };

        // Inside array: write_string and write_raw aliasing w.view() across separator reallocation.
        for (int indent : {-1, 2}) {
            base::StrBuf buf;
            base::JsonWriter w(buf, {.indent = indent});
            w.begin_array();
            w.write_int(1);
            pad_to_exact_cap(buf);
            const base::String snap_before_str(w.view());
            w.write_string(w.view());

            pad_to_exact_cap(buf);
            const base::usize raw_start = w.view().find('1');
            ASSERT_NE(raw_start, base::StrView::npos);
            w.write_raw(w.view().substr(raw_start, 1));
            w.end_array();

            auto parsed = base::parse_json(w.view());
            ASSERT_TRUE(parsed.has_value()) << w.view().data();
            ASSERT_EQ(parsed->size(), 3u);
            EXPECT_EQ((*parsed)[0].as_i64(), 1);
            EXPECT_EQ((*parsed)[1].as_str(), snap_before_str.view());
            EXPECT_EQ((*parsed)[2].as_i64(), 1);
        }

        // Inside object: key, write_string, and write_raw aliasing w.view() across separator reallocation.
        for (int indent : {-1, 2}) {
            base::StrBuf buf;
            base::JsonWriter w(buf, {.indent = indent});
            w.begin_object();
            w.key("seed");
            w.write_int(7);
            pad_to_exact_cap(buf);
            const base::String expected_key(w.view());
            w.key(w.view());

            pad_to_exact_cap(buf);
            const base::String expected_val(w.view());
            w.write_string(w.view());

            w.key("raw");
            pad_to_exact_cap(buf);
            const base::usize digit_pos = w.view().find('7');
            ASSERT_NE(digit_pos, base::StrView::npos);
            w.write_raw(w.view().substr(digit_pos, 1));
            w.end_object();

            auto parsed = base::parse_json(w.view());
            ASSERT_TRUE(parsed.has_value()) << w.view().data();
            EXPECT_EQ((*parsed)["seed"].as_i64(), 7);
            EXPECT_EQ((*parsed)[expected_key.view()].as_str(), expected_val.view());
            EXPECT_EQ((*parsed)["raw"].as_i64(), 7);
        }
    }
}

TEST(JsonWriterTest, SortKeysOption) {
    base::Json nested = base::Json::object();
    nested["z"] = 1;
    nested["a"] = base::Json::object();
    nested["a"]["d"] = 4;
    nested["a"]["b"] = 2;
    nested["a"]["c"] = 3;
    nested["m"] = base::Json::array();
    nested["m"].push_back(base::Json::object());
    nested["m"][0]["beta"] = true;
    nested["m"][0]["alpha"] = false;

    EXPECT_EQ(base::dump_json(nested), R"({"z":1,"a":{"d":4,"b":2,"c":3},"m":[{"beta":true,"alpha":false}]})");
    EXPECT_EQ(base::dump_json(nested, {.sort_keys = true}), R"({"a":{"b":2,"c":3,"d":4},"m":[{"alpha":false,"beta":true}],"z":1})");
    // Original DOM remains unsorted.
    EXPECT_FALSE(nested.is_sorted_object());
    EXPECT_EQ(nested.as_object().data()[0].first, "z");

    // > 16 keys exercises SmallVec<usize, 16> heap spill in write_dom sort_keys path.
    base::Json wide = base::Json::object();
    for (int i = 19; i >= 0; --i) {
        wide[base::format("k{:02d}", i)] = i;
    }
    const base::String sorted_wide = base::dump_json(wide, {.sort_keys = true});
    auto parsed = base::parse_json(sorted_wide);
    ASSERT_TRUE(parsed.has_value());
    ASSERT_EQ(parsed->size(), 20u);
    for (base::usize i = 0; i < 20; ++i) {
        EXPECT_EQ(parsed->as_object().data()[i].first, base::format("k{:02d}", i));
        EXPECT_EQ(parsed->as_object().data()[i].second.as_i64(), static_cast<base::i64>(i));
    }
}

// --- Compact Owned DOM ---

TEST(JsonDomTest, ConstructorsZeroAllocEmptyAndAccessors) {
    // Null, bool, signed/unsigned ints, floats, strings, std interop.
    base::Json j_null;
    base::Json j_nullptr(nullptr);
    const char *null_cstr = nullptr;
    base::Json j_null_cstr(null_cstr);
    EXPECT_TRUE(j_null.is_null() && j_null.empty() && j_null.size() == 0);
    EXPECT_TRUE(j_nullptr.is_null());
    EXPECT_TRUE(j_null_cstr.is_null());
    EXPECT_FALSE(j_null.try_bool().has_value());
    EXPECT_FALSE(j_null.try_i64().has_value());
    EXPECT_FALSE(j_null.try_u64().has_value());
    EXPECT_FALSE(j_null.try_f64().has_value());
    EXPECT_FALSE(j_null.try_str().has_value());
    EXPECT_EQ(j_null.try_string(), nullptr);
    EXPECT_EQ(j_null.try_array(), nullptr);
    EXPECT_EQ(j_null.try_object(), nullptr);
    EXPECT_FALSE(j_null.bool_or());
    EXPECT_TRUE(j_null.bool_or(true));
    EXPECT_EQ(j_null.i64_or(), 0);
    EXPECT_EQ(j_null.i64_or(-5), -5);
    EXPECT_EQ(j_null.u64_or(), 0u);
    EXPECT_EQ(j_null.u64_or(7u), 7u);
    EXPECT_EQ(j_null.f64_or(), 0.0);
    EXPECT_EQ(j_null.f64_or(2.5), 2.5);
    EXPECT_EQ(j_null.str_or(), "");
    EXPECT_EQ(j_null.str_or("fallback"), "fallback");

    base::Json j_bool(true);
    EXPECT_TRUE(j_bool.is_bool() && !j_bool.is_number() && !j_bool.empty());
    ASSERT_TRUE(j_bool.try_bool().has_value());
    EXPECT_TRUE(*j_bool.try_bool());
    EXPECT_TRUE(j_bool.as_bool());
    EXPECT_TRUE(j_bool.bool_or(false));
    EXPECT_EQ(j_bool.i64_or(-1), -1);
    EXPECT_FALSE(j_bool.try_i64().has_value());

    base::Json j_zero(0);
    EXPECT_TRUE(j_zero.is_int() && j_zero.is_number());
    ASSERT_TRUE(j_zero.try_i64().has_value());
    EXPECT_EQ(*j_zero.try_i64(), 0);
    ASSERT_TRUE(j_zero.try_u64().has_value());
    EXPECT_EQ(*j_zero.try_u64(), 0u);
    ASSERT_TRUE(j_zero.try_f64().has_value());
    EXPECT_EQ(*j_zero.try_f64(), 0.0);
    EXPECT_EQ(j_zero.as_i64(), 0);
    EXPECT_EQ(j_zero.as_u64(), 0u);
    EXPECT_EQ(j_zero.as_f64(), 0.0);
    EXPECT_EQ(j_zero.i64_or(-1), 0);
    EXPECT_EQ(j_zero.u64_or(99), 0u);
    EXPECT_EQ(j_zero.f64_or(-1.0), 0.0);

    base::Json j_i8(static_cast<base::i8>(-5));
    base::Json j_u8(static_cast<base::u8>(200));
    EXPECT_TRUE(j_i8.is_int() && j_i8.as_i64() == -5);
    EXPECT_TRUE(j_u8.is_uint() && j_u8.as_u64() == 200u);

    base::Json j_neg(-42);
    EXPECT_TRUE(j_neg.is_int());
    EXPECT_EQ(j_neg.as_i64(), -42);
    EXPECT_FALSE(j_neg.try_u64().has_value());
    EXPECT_EQ(j_neg.u64_or(99), 99u);
    EXPECT_EQ(j_neg.as_f64(), -42.0);

    base::Json j_uint(std::numeric_limits<base::u64>::max());
    EXPECT_TRUE(j_uint.is_uint());
    ASSERT_TRUE(j_uint.try_u64().has_value());
    EXPECT_EQ(*j_uint.try_u64(), std::numeric_limits<base::u64>::max());
    EXPECT_FALSE(j_uint.try_i64().has_value());
    EXPECT_EQ(j_uint.as_u64(), std::numeric_limits<base::u64>::max());
    EXPECT_EQ(j_uint.i64_or(-7), -7);

    base::Json j_dbl(3.5);
    EXPECT_TRUE(j_dbl.is_double() && j_dbl.is_number());
    ASSERT_TRUE(j_dbl.try_f64().has_value());
    EXPECT_EQ(*j_dbl.try_f64(), 3.5);
    EXPECT_FALSE(j_dbl.try_i64().has_value());
    EXPECT_FALSE(j_dbl.try_u64().has_value());
    EXPECT_EQ(j_dbl.as_f64(), 3.5);
    EXPECT_EQ(j_dbl.f64_or(-1.0), 3.5);
    EXPECT_EQ(j_dbl.i64_or(-1), -1);
    EXPECT_EQ(j_dbl.u64_or(99), 99u);

    base::Json j_whole_dbl(42.0);
    EXPECT_EQ(j_whole_dbl.try_i64(), base::Optional<base::i64>(42));
    EXPECT_EQ(j_whole_dbl.try_u64(), base::Optional<base::u64>(42u));
    EXPECT_EQ(j_whole_dbl.as_i64(), 42);
    EXPECT_EQ(j_whole_dbl.as_u64(), 42u);
    EXPECT_EQ(j_whole_dbl.i64_or(-1), 42);
    EXPECT_EQ(j_whole_dbl.u64_or(99), 42u);

    base::Json j_str_lit("hello");
    base::Json j_str_sv(base::StrView("world"));
    base::Json j_str_std(std::string("std-str"));
    base::Json j_str_stdsv(std::string_view("std-sv"));
    EXPECT_TRUE(j_str_lit.is_string() && j_str_lit.size() == 5 && !j_str_lit.empty());
    EXPECT_EQ(j_str_lit.as_str(), "hello");
    EXPECT_EQ(j_str_lit.str_or("fallback"), "hello");
    ASSERT_TRUE(j_str_lit.try_str().has_value());
    EXPECT_EQ(*j_str_lit.try_str(), "hello");
    ASSERT_NE(j_str_lit.try_string(), nullptr);
    EXPECT_EQ(*j_str_lit.try_string(), "hello");
    EXPECT_FALSE(j_zero.try_str().has_value());
    EXPECT_EQ(j_zero.try_string(), nullptr);
    EXPECT_EQ(j_str_sv.as_str(), "world");
    EXPECT_EQ(j_str_std.as_str(), "std-str");
    EXPECT_EQ(j_str_stdsv.as_str(), "std-sv");

    // Unambiguous zero-header comparisons against C-strings, base/std strings, scalars, and nullptr.
    EXPECT_TRUE(j_str_lit == "hello");
    EXPECT_TRUE("hello" == j_str_lit);
    EXPECT_TRUE(j_str_lit == std::string("hello"));
    EXPECT_TRUE(std::string("hello") == j_str_lit);
    EXPECT_TRUE(j_str_lit == std::string_view("hello"));
    EXPECT_TRUE(std::string_view("hello") == j_str_lit);
    EXPECT_TRUE(j_str_lit == base::String("hello"));
    EXPECT_TRUE(j_str_lit == base::StrView("hello"));
    EXPECT_TRUE(base::Json(42) == 42);
    EXPECT_TRUE(42 == base::Json(42));
    EXPECT_TRUE(j_bool == true);
    EXPECT_TRUE(true == j_bool);
    EXPECT_TRUE(j_null == nullptr);
    EXPECT_TRUE(nullptr == j_null);

    j_str_lit.as_string().append("!");
    EXPECT_EQ(j_str_lit.as_str(), "hello!");
    const base::Json &const_str = j_str_lit;
    EXPECT_EQ(const_str.as_string(), "hello!");
    ASSERT_NE(const_str.try_string(), nullptr);
    EXPECT_EQ(*const_str.try_string(), "hello!");

    // Empty arrays and objects live inline inside Json::Storage with zero heap allocation.
    const base::Json empty_arr = base::Json::array();
    const base::Json empty_obj = base::Json::object();
    const base::Json empty_sorted = base::Json::sorted_object();
    EXPECT_TRUE(empty_arr.is_array() && empty_arr.empty() && empty_arr.size() == 0);
    EXPECT_EQ(empty_arr.as_array().data(), nullptr);
    EXPECT_EQ(empty_arr.as_array().capacity(), 0u);
    ASSERT_NE(empty_arr.try_array(), nullptr);
    EXPECT_EQ(empty_arr.try_object(), nullptr);
    EXPECT_TRUE(empty_obj.is_object() && !empty_obj.is_sorted_object() && empty_obj.empty());
    EXPECT_EQ(empty_obj.as_object().data(), nullptr);
    EXPECT_EQ(empty_obj.as_object().capacity(), 0u);
    ASSERT_NE(empty_obj.try_object(), nullptr);
    EXPECT_EQ(empty_obj.try_array(), nullptr);
    EXPECT_TRUE(empty_sorted.is_object() && empty_sorted.is_sorted_object() && empty_sorted.empty());
    EXPECT_TRUE(empty_sorted.as_object().is_sorted());
    EXPECT_EQ(empty_sorted.as_object().data(), nullptr);
    EXPECT_EQ(empty_sorted.as_object().capacity(), 0u);

    const base::Json copied_empty_arr = empty_arr;
    const base::Json copied_empty_sorted = empty_sorted;
    EXPECT_EQ(copied_empty_arr.as_array().data(), nullptr);
    EXPECT_EQ(copied_empty_sorted.as_object().data(), nullptr);
    EXPECT_TRUE(copied_empty_sorted.is_sorted_object());

    // Parsed empty containers also stay zero-alloc.
    auto parsed_empty_arr = base::parse_json("[]");
    auto parsed_empty_obj = base::parse_json("{}", {.sort_keys = true});
    ASSERT_TRUE(parsed_empty_arr.has_value() && parsed_empty_obj.has_value());
    EXPECT_EQ(parsed_empty_arr->as_array().data(), nullptr);
    EXPECT_EQ(parsed_empty_obj->as_object().data(), nullptr);
    EXPECT_TRUE(parsed_empty_obj->is_sorted_object());

    // Explicit object/array construction + set/find/try_object/try_array accessors.
    base::Json obj = base::Json::object();
    obj["x"] = 10;
    obj.set("y", 20);
    EXPECT_TRUE(obj.is_object() && !obj.is_sorted_object());
    EXPECT_EQ(obj["x"].as_i64(), 10);
    EXPECT_EQ(obj["y"].as_i64(), 20);
    EXPECT_TRUE(obj.contains("x"));
    EXPECT_FALSE(obj.contains("missing"));
    EXPECT_EQ(obj.find("missing"), nullptr);
    ASSERT_NE(obj.try_object(), nullptr);
    EXPECT_EQ(obj.try_object()->find_value("y")->as_i64(), 20);
    EXPECT_EQ(obj.try_object()->find_value("missing"), nullptr);

    const base::Json &const_obj = obj;
    ASSERT_NE(const_obj.find("x"), nullptr);
    EXPECT_EQ(const_obj.find("x")->as_i64(), 10);
    EXPECT_EQ(const_obj.find("missing"), nullptr);
    ASSERT_NE(const_obj.try_object(), nullptr);
    EXPECT_EQ(const_obj.try_object()->find_value("x")->as_i64(), 10);

    base::Json arr = base::Json::array();
    arr.push_back(1);
    arr.push_back("two");
    ASSERT_NE(arr.try_array(), nullptr);
    arr.try_array()->emplace_back(true);
    EXPECT_TRUE(arr.is_array() && arr.size() == 3);
    EXPECT_EQ(arr[0].as_i64(), 1);
    EXPECT_EQ(arr[1].as_str(), "two");
    EXPECT_TRUE(arr[2].as_bool());
    EXPECT_EQ(arr.as_array().front().as_i64(), 1);
    EXPECT_TRUE(arr.as_array().back().as_bool());
    EXPECT_EQ(arr.as_array().get(1)->as_str(), "two");
    EXPECT_EQ(arr.as_array().get(99), nullptr);
    arr.as_array().pop_back();
    EXPECT_EQ(arr.size(), 2u);
}

TEST(JsonDomTest, AliasingSafeSelfAssignment) {
    // Copy-assign child object back into parent.
    {
        base::Json root = base::Json::object();
        root["child"] = base::Json::object();
        root["child"]["name"] = "deep-heap-string-exceeding-23-byte-sso-buffer";
        root["child"]["nums"] = base::Json::array();
        root["child"]["nums"].push_back(1);
        root["child"]["nums"].push_back(2);
        root["other"] = "discarded";

        root = root["child"];
        EXPECT_TRUE(root.is_object());
        EXPECT_EQ(root["name"].as_str(), "deep-heap-string-exceeding-23-byte-sso-buffer");
        EXPECT_EQ(root["nums"][1].as_i64(), 2);
        EXPECT_FALSE(root.contains("other"));
    }

    // Move-assign child object back into parent via both operator[] and find().
    {
        base::Json root = base::Json::object();
        root["child"] = base::Json::object();
        root["child"]["payload"] = "move-heap-string-exceeding-23-byte-sso-buffer";
        root["child"]["flag"] = true;
        root["sibling"] = 999;

        root = base::move(*root.find("child"));
        EXPECT_TRUE(root.is_object());
        EXPECT_EQ(root["payload"].as_str(), "move-heap-string-exceeding-23-byte-sso-buffer");
        EXPECT_TRUE(root["flag"].as_bool());
        EXPECT_FALSE(root.contains("sibling"));
    }

    // Move-assign array element back into parent array via as_array()[0].
    {
        base::Json arr = base::Json::array();
        base::Json inner = base::Json::array();
        inner.push_back("nested-long-string-exceeding-sso-threshold");
        arr.push_back(inner);
        arr.push_back(42);
        arr = base::move(arr.as_array()[0]);
        EXPECT_TRUE(arr.is_array() && arr.size() == 1);
        EXPECT_EQ(arr[0].as_str(), "nested-long-string-exceeding-sso-threshold");
    }

    // Assign parent copy into its own child: RHS copies original root before LHS inserts "self" (no spurious "self": null).
    {
        base::Json root = base::Json::object();
        root["a"] = 1;
        root["msg"] = "original-root-heap-string-exceeding-sso-buffer";
        const base::Json expected_snapshot = root;
        root["self"] = root;
        EXPECT_EQ(root["self"], expected_snapshot);
        EXPECT_FALSE(root["self"].contains("self"));
        EXPECT_EQ(root["self"].size(), 2u);
        EXPECT_EQ(root["self"]["a"].as_i64(), 1);
        EXPECT_EQ(root["self"]["msg"].as_str(), "original-root-heap-string-exceeding-sso-buffer");

        base::Json arr = base::Json::array();
        arr.push_back("element-long-string-exceeding-sso-capacity");
        arr.push_back(arr[0]);
        EXPECT_EQ(arr.size(), 2u);
        EXPECT_EQ(arr[0], arr[1]);
    }

    // Full-capacity JsonObject: obj["new"] = obj["old"] triggers reallocation on LHS after RHS by-value copy.
    for (bool sorted : {false, true}) {
        base::Json obj = sorted ? base::Json::sorted_object() : base::Json::object();
        obj["old"] = "heap-string-value-exceeding-23-byte-sso-buffer";
        const base::usize cap = obj.as_object().capacity();
        ASSERT_GT(cap, 0u);
        for (base::usize i = 1; i < cap; ++i) {
            obj[base::format("pad_{:02d}", i)] = base::format("sibling-heap-payload-{:02d}-exceeding-sso", i);
        }
        ASSERT_EQ(obj.size(), obj.as_object().capacity());
        obj["new"] = obj["old"];
        EXPECT_EQ(obj.size(), cap + 1);
        EXPECT_EQ(obj["old"].as_str(), "heap-string-value-exceeding-23-byte-sso-buffer");
        EXPECT_EQ(obj["new"].as_str(), "heap-string-value-exceeding-23-byte-sso-buffer");
    }

    // Full-capacity JsonArray: emplace_back() = arr[0] and push_back(arr[0]) survive reallocation without UAF.
    {
        base::Json arr = base::Json::array();
        arr.push_back("array-element-0-long-heap-string-exceeding-sso");
        const base::usize cap = arr.as_array().capacity();
        ASSERT_GT(cap, 0u);
        for (base::usize i = 1; i < cap; ++i) {
            arr.push_back(base::format("array-pad-{:02d}-long-heap-string-exceeding-sso", i));
        }
        ASSERT_EQ(arr.size(), arr.as_array().capacity());
        arr.as_array().emplace_back() = arr[0];
        EXPECT_EQ(arr.size(), cap + 1);
        EXPECT_EQ(arr[0].as_str(), "array-element-0-long-heap-string-exceeding-sso");
        EXPECT_EQ(arr[cap].as_str(), "array-element-0-long-heap-string-exceeding-sso");

        while (arr.size() < arr.as_array().capacity()) {
            arr.push_back(0);
        }
        const base::usize full_cap = arr.as_array().capacity();
        arr.as_array().push_back(arr[0]);
        EXPECT_EQ(arr.size(), full_cap + 1);
        EXPECT_EQ(arr[full_cap].as_str(), "array-element-0-long-heap-string-exceeding-sso");
    }

    // Copy-assign and move-assign nested JsonArray directly via as_array() ([[1, "nested"]]).
    {
        base::Json root = base::Json::array();
        base::Json inner = base::Json::array();
        inner.push_back(1);
        inner.push_back("nested-copy-heap-string-exceeding-23-byte-sso");
        root.push_back(inner);
        root.push_back("discarded-sibling");

        root.as_array() = root[0].as_array();
        ASSERT_EQ(root.size(), 2u);
        EXPECT_EQ(root[0].as_i64(), 1);
        EXPECT_EQ(root[1].as_str(), "nested-copy-heap-string-exceeding-23-byte-sso");
    }
    {
        base::Json root = base::Json::array();
        base::Json inner = base::Json::array();
        inner.push_back(1);
        inner.push_back("nested-move-heap-string-exceeding-23-byte-sso");
        root.push_back(inner);
        root.push_back("discarded-sibling");

        root.as_array() = base::move(root[0].as_array());
        ASSERT_EQ(root.size(), 2u);
        EXPECT_EQ(root[0].as_i64(), 1);
        EXPECT_EQ(root[1].as_str(), "nested-move-heap-string-exceeding-23-byte-sso");
    }

    // JsonObject child-to-parent copy/move assignment via as_object() and aliased key insertion.
    {
        base::Json root = base::Json::object();
        root["child"] = base::Json::object();
        root["child"]["k"] = "nested-val-long-enough-for-heap-allocation";
        root["other"] = 123;
        root.as_object() = root["child"].as_object();
        EXPECT_EQ(root.size(), 1u);
        EXPECT_EQ(root["k"].as_str(), "nested-val-long-enough-for-heap-allocation");
    }
    {
        base::Json root = base::Json::object();
        root["child"] = base::Json::object();
        root["child"]["k"] = "nested-move-obj-long-enough-for-heap-alloc";
        root["other"] = 123;
        root.as_object() = base::move(root["child"].as_object());
        EXPECT_EQ(root.size(), 1u);
        EXPECT_EQ(root["k"].as_str(), "nested-move-obj-long-enough-for-heap-alloc");
    }
    {
        base::JsonObject obj2;
        obj2["long_key_exceeding_sso_buffer_size"] = "target_key_exceeding_sso_buffer_size";
        obj2[obj2["long_key_exceeding_sso_buffer_size"].as_str()] = 77;
        EXPECT_EQ(obj2["target_key_exceeding_sso_buffer_size"].as_i64(), 77);
    }
}

TEST(JsonDomTest, InsertionOrderedVsSortedAndDuplicateKeyLastWins) {
    // Insertion-ordered object preserves insertion order.
    base::Json ordered = base::Json::object();
    ordered["z"] = 1;
    ordered["a"] = 2;
    ordered["m"] = 3;
    ordered["a"] = 20; // updates in-place keeping position
    ASSERT_EQ(ordered.size(), 3u);
    EXPECT_EQ(base::dump_json(ordered), R"({"z":1,"a":20,"m":3})");

    // Sorted object maintains sorted order on operator[], insert_or_assign, set, find, erase.
    base::Json sorted = base::Json::sorted_object();
    sorted["z"] = 1;
    sorted["a"] = 2;
    sorted["m"] = 3;
    sorted.as_object().insert_or_assign("b", 4);
    sorted.as_object().set("m", 30);
    EXPECT_TRUE(sorted.is_sorted_object());
    EXPECT_EQ(base::dump_json(sorted), R"({"a":2,"b":4,"m":30,"z":1})");
    EXPECT_EQ(sorted.as_object().find("b")->second.as_i64(), 4);
    EXPECT_EQ(sorted.as_object().find("missing"), sorted.as_object().end());
    EXPECT_TRUE(sorted.as_object().erase("b"));
    EXPECT_FALSE(sorted.as_object().erase("b"));
    EXPECT_EQ(base::dump_json(sorted), R"({"a":2,"m":30,"z":1})");

    // Calling sort_keys() on an insertion-ordered object updates is_sorted_object().
    ordered.as_object().push_back("a", 99); // manual duplicate
    ordered.as_object().sort_keys();
    EXPECT_TRUE(ordered.is_sorted_object());
    EXPECT_EQ(base::dump_json(ordered), R"({"a":99,"m":3,"z":1})");

    // Duplicate-key last-wins in parse_json (both unsorted and sorted modes).
    const base::StrView dup = R"({"b":1,"a":2,"b":3,"c":4,"a":5})";
    auto p_unsorted = base::parse_json(dup);
    ASSERT_TRUE(p_unsorted.has_value());
    EXPECT_FALSE(p_unsorted->is_sorted_object());
    EXPECT_EQ(p_unsorted->size(), 3u);
    EXPECT_EQ((*p_unsorted)["b"].as_i64(), 3);
    EXPECT_EQ((*p_unsorted)["a"].as_i64(), 5);
    EXPECT_EQ((*p_unsorted)["c"].as_i64(), 4);
    EXPECT_EQ(base::dump_json(*p_unsorted), R"({"b":3,"a":5,"c":4})");

    auto p_sorted = base::parse_json(dup, {.sort_keys = true});
    ASSERT_TRUE(p_sorted.has_value());
    EXPECT_TRUE(p_sorted->is_sorted_object());
    EXPECT_EQ(base::dump_json(*p_sorted), R"({"a":5,"b":3,"c":4})");

    base::JsonReader sorted_reader(dup, {.sort_keys = true});
    base::Json reader_dom;
    ASSERT_TRUE(sorted_reader.read_dom(reader_dom));
    ASSERT_TRUE(sorted_reader.expect_eof());
    EXPECT_TRUE(reader_dom.is_sorted_object());
    EXPECT_EQ(base::dump_json(reader_dom), R"({"a":5,"b":3,"c":4})");
}

TEST(JsonDomTest, CrossTypeNumericAndOrderSensitiveEquality) {
    // Exact cross-type numeric equality.
    EXPECT_TRUE(base::json_equal(base::Json(42), base::Json(42u)));
    EXPECT_TRUE(base::json_equal(base::Json(42), base::Json(42.0)));
    EXPECT_TRUE(base::json_equal(base::Json(42u), base::Json(42.0)));
    EXPECT_TRUE(base::json_equal(base::Json(0), base::Json(-0.0)));
    EXPECT_TRUE(base::json_equal(base::Json(0u), base::Json(-0.0)));
    EXPECT_FALSE(base::json_equal(base::Json(-1), base::Json(std::numeric_limits<base::u64>::max())));
    EXPECT_FALSE(base::json_equal(base::Json(42), base::Json(42.5)));

    // Precision boundaries beyond 2^53 must NOT falsely compare equal.
    const base::i64 two53_plus1_i = (1LL << 53) + 1;
    const base::u64 two53_plus1_u = (1ULL << 53) + 1;
    const base::f64 two53_d = 9007199254740992.0;
    EXPECT_FALSE(base::json_equal(base::Json(two53_plus1_i), base::Json(two53_d)));
    EXPECT_FALSE(base::json_equal(base::Json(two53_plus1_u), base::Json(two53_d)));
    EXPECT_TRUE(base::json_equal(base::Json(1LL << 53), base::Json(two53_d)));

    // 64-bit integer boundary doubles.
    EXPECT_TRUE(base::json_equal(base::Json(std::numeric_limits<base::i64>::min()), base::Json(-9223372036854775808.0)));
    EXPECT_FALSE(base::json_equal(base::Json(std::numeric_limits<base::i64>::max()), base::Json(9223372036854775808.0)));
    EXPECT_FALSE(base::json_equal(base::Json(std::numeric_limits<base::u64>::max()), base::Json(18446744073709551616.0)));

    // NaN never equals anything.
    const base::Json nan_j(std::numeric_limits<double>::quiet_NaN());
    EXPECT_FALSE(base::json_equal(nan_j, nan_j));
    EXPECT_FALSE(base::json_equal(nan_j, base::Json(0)));

    // Object order sensitivity.
    auto a = base::parse_json(R"({"x":1,"y":{"p":true,"q":false}})");
    auto b = base::parse_json(R"({"y":{"q":false,"p":true},"x":1})");
    ASSERT_TRUE(a.has_value() && b.has_value());
    EXPECT_TRUE(base::json_equal(*a, *b, false));
    EXPECT_EQ(*a, *b);
    EXPECT_FALSE(base::json_equal(*a, *b, true));

    // Huge integer falling back to double in parse_json.
    auto huge = base::parse_json("100000000000000000000");
    ASSERT_TRUE(huge.has_value());
    EXPECT_TRUE(huge->is_double());
    EXPECT_EQ(huge->as_f64(), 1e20);
}

TEST(JsonDomTest, DuplicateKeyObjectEqualityIsSymmetric) {
    // Small (size <= 32) duplicate-key objects: ("x",1),("x",1) vs ("x",1),("x",2) must be false in both directions.
    {
        base::Json a = base::Json::object();
        a.as_object().push_back("x", 1);
        a.as_object().push_back("x", 1);

        base::Json b = base::Json::object();
        b.as_object().push_back("x", 1);
        b.as_object().push_back("x", 2);

        EXPECT_FALSE(a == b);
        EXPECT_FALSE(b == a);
        EXPECT_FALSE(base::json_equal(a, b, false));
        EXPECT_FALSE(base::json_equal(b, a, false));

        base::Json c = base::Json::object();
        c.as_object().push_back("x", 2);
        c.as_object().push_back("x", 1);
        EXPECT_TRUE(b == c);
        EXPECT_TRUE(c == b);
        EXPECT_FALSE(base::json_equal(b, c, true));
        EXPECT_FALSE(base::json_equal(c, b, true));

        base::Json d = base::Json::object();
        d.as_object().push_back("x", 1.0);
        d.as_object().push_back("x", 1u);
        EXPECT_TRUE(a == d);
        EXPECT_TRUE(d == a);

        base::Json e = base::Json::object();
        e.as_object().push_back("x", 1);
        e.as_object().push_back("y", 1);
        EXPECT_FALSE(a == e);
        EXPECT_FALSE(e == a);
    }

    // Large (size > 32) duplicate-key objects exercising hash-table duplicate detection + matched-index fallback.
    {
        constexpr int kUnique = 38;
        base::Json big_a = base::Json::object();
        base::Json big_b = base::Json::object();
        base::Json big_c = base::Json::object();
        base::Json big_unique = base::Json::object();
        for (int i = 0; i < kUnique; ++i) {
            big_a.as_object().push_back(base::format("k{:02d}", i), i);
            big_unique.as_object().push_back(base::format("k{:02d}", i), i);
        }
        big_a.as_object().push_back("x", 1);
        big_a.as_object().push_back("x", 1);

        for (int i = kUnique - 1; i >= 0; --i) {
            big_b.as_object().push_back(base::format("k{:02d}", i), i);
            big_c.as_object().push_back(base::format("k{:02d}", i), i);
        }
        big_b.as_object().push_back("x", 1);
        big_b.as_object().push_back("x", 2);
        big_c.as_object().push_back("x", 2);
        big_c.as_object().push_back("x", 1);

        big_unique.as_object().push_back("x", 1);
        big_unique.as_object().push_back("y", 1);

        ASSERT_EQ(big_a.size(), 40u);
        ASSERT_EQ(big_b.size(), 40u);
        EXPECT_FALSE(big_a == big_b);
        EXPECT_FALSE(big_b == big_a);
        EXPECT_TRUE(big_b == big_c);
        EXPECT_TRUE(big_c == big_b);
        EXPECT_FALSE(big_a == big_unique);
        EXPECT_FALSE(big_unique == big_a);
    }
}

TEST(JsonDomTest, ComplexRoundTrip) {
    const base::StrView src = R"({
        "title": "Etude in C\u0023 minor \uD83C\uDFBC",
        "measures": [
            {"index": 1, "tempo": 120.5, "active": true, "notes": []},
            {"index": 2, "tempo": 60, "active": false, "extra": null, "meta": {}}
        ],
        "big_u64": 18446744073709551615,
        "min_i64": -9223372036854775808
    })";
    auto parsed = base::parse_json(src);
    ASSERT_TRUE(parsed.has_value());

    const base::String compact = base::dump_json(*parsed);
    const base::String pretty = base::dump_json(*parsed, {.indent = 2});

    auto r1 = base::parse_json(compact);
    auto r2 = base::parse_json(pretty);
    ASSERT_TRUE(r1.has_value() && r2.has_value());
    EXPECT_TRUE(base::json_equal(*parsed, *r1, true));
    EXPECT_TRUE(base::json_equal(*parsed, *r2, true));
}

TEST(JsonDomTest, RelocationStressAndLargeSortedDedup) {
    // Exercise TriviallyRelocatable<Json> realloc/memmove paths across Vec and SmallVec growth/erase.
    base::SmallVec<base::Json, 4> svec;
    for (int i = 0; i < 24; ++i) {
        base::Json item = base::Json::object();
        item["id"] = i;
        item["label"] = base::format("item-number-{:02d}-with-heap-backing-string", i);
        item["arr"] = base::Json::array();
        item["arr"].push_back(i * 2);
        item["arr"].push_back(static_cast<base::u64>(i) + 1000u);
        svec.push_back(base::move(item));
    }
    svec.erase(svec.begin() + 5, svec.begin() + 10);
    ASSERT_EQ(svec.size(), 19u);
    EXPECT_EQ(svec[4]["id"].as_i64(), 4);
    EXPECT_EQ(svec[5]["id"].as_i64(), 10);
    EXPECT_EQ(svec[18]["label"].as_str(), "item-number-23-with-heap-backing-string");

    // Exercise Json(JsonArray) and Json(JsonObject) ctors (empty zero-alloc + non-empty).
    base::Json empty_from_arr{base::JsonArray{}};
    base::Json empty_from_obj{base::JsonObject::sorted()};
    EXPECT_EQ(empty_from_arr.as_array().data(), nullptr);
    EXPECT_EQ(empty_from_obj.as_object().data(), nullptr);
    EXPECT_TRUE(empty_from_obj.is_sorted_object());

    // Namespace-scope base::swap for Json, JsonArray, and JsonObject.
    {
        base::Json a = base::Json::array();
        a.push_back(1);
        base::Json b = base::Json::sorted_object();
        b.set("k", "val");
        base::swap(a, b);
        EXPECT_TRUE(a.is_sorted_object() && a["k"].as_str() == "val");
        EXPECT_TRUE(b.is_array() && b.size() == 1u && b[0].as_i64() == 1);

        base::JsonArray arr1;
        arr1.push_back(10);
        base::JsonArray arr2;
        arr2.push_back(20);
        arr2.push_back(30);
        base::swap(arr1, arr2);
        EXPECT_EQ(arr1.size(), 2u);
        EXPECT_EQ(arr2.size(), 1u);
        EXPECT_EQ(arr1[1].as_i64(), 30);
        EXPECT_NE(arr1, arr2);

        base::JsonObject obj1 = base::JsonObject::sorted();
        obj1.set("a", 1);
        base::JsonObject obj2 = base::JsonObject::unsorted();
        obj2.set("z", 2);
        base::swap(obj1, obj2);
        EXPECT_FALSE(obj1.is_sorted());
        EXPECT_TRUE(obj2.is_sorted());
        EXPECT_EQ(obj1.find_value("z")->as_i64(), 2);
        EXPECT_EQ(obj2.find_value("a")->as_i64(), 1);
    }

    // 32-key object with duplicates across merge-sort threshold (> 16).
    base::JsonWriter w;
    w.begin_object();
    for (int i = 25; i >= 0; --i) {
        w.key(base::format("k{:02d}", i));
        w.write_int(i);
    }
    // Overwrite several keys later in the stream to verify stable sort + last-wins.
    for (int i = 0; i < 26; i += 5) {
        w.key(base::format("k{:02d}", i));
        w.write_int(i + 1000);
    }
    w.end_object();

    auto sorted = base::parse_json(w.view(), {.sort_keys = true});
    ASSERT_TRUE(sorted.has_value());
    EXPECT_TRUE(sorted->is_sorted_object());
    ASSERT_EQ(sorted->size(), 26u);
    const auto *entries = sorted->as_object().data();
    for (base::usize i = 0; i < 26; ++i) {
        EXPECT_EQ(entries[i].first, base::format("k{:02d}", i));
        const base::i64 expected = (i % 5 == 0) ? static_cast<base::i64>(i + 1000) : static_cast<base::i64>(i);
        EXPECT_EQ(entries[i].second.as_i64(), expected);
    }
}

TEST(JsonWriterTest, ScopesRaiiAndMove) {
    // Nested ObjectScope + ArrayScope in compact and pretty modes.
    {
        base::JsonWriter w;
        {
            auto root = w.object_scope();
            w.key("nums");
            {
                auto arr = w.array_scope();
                w.write_int(1);
                w.write_int(2);
            }
            w.key("meta");
            {
                auto moved_src = w.object_scope();
                auto moved_dst = base::move(moved_src);
                w.key("ok");
                w.write_bool(true);
            }
        }
        EXPECT_EQ(w.view(), R"({"nums":[1,2],"meta":{"ok":true}})");
    }
    {
        base::JsonWriter w({.indent = 2});
        {
            auto arr = w.array_scope();
            {
                auto obj = w.object_scope();
                w.key("k");
                w.write_string("v");
            }
        }
        EXPECT_EQ(w.view(), "[\n  {\n    \"k\": \"v\"\n  }\n]");
    }
}

TEST(JsonBoundaryTest, SwarBoundariesAllOffsetsAndLengths) {
    // Exercise 8-byte SWAR loops across lengths 0..65 and every alignment offset 0..7.
    for (base::usize len = 0; len <= 65; ++len) {
        base::String clean(len, 'a');
        for (base::usize i = 0; i < len; ++i) {
            clean[i] = static_cast<char>('A' + (i % 26));
        }

        // Clean ASCII write -> read -> skip round-trip.
        base::JsonWriter w;
        w.write_string(clean.view());
        {
            base::JsonReader r(w.view());
            base::String decoded;
            ASSERT_TRUE(r.read_string(decoded)) << "len=" << len;
            ASSERT_TRUE(r.expect_eof()) << "len=" << len;
            EXPECT_EQ(decoded, clean);
        }
        {
            base::JsonReader r(w.view());
            ASSERT_TRUE(r.skip_value()) << "len=" << len;
            ASSERT_TRUE(r.expect_eof()) << "len=" << len;
        }
    }

    // Place special characters (", \, /, DEL, ctrl 0x01, valid UTF-8, invalid UTF-8) at every byte offset 0..24.
    for (base::usize pos = 0; pos <= 24; ++pos) {
        const base::usize total = pos + 11; // ensures bytes both before and after the 8-byte SWAR boundary
        base::String base_s(total, 'x');

        // Quote and backslash escaping round-trip.
        for (char special : {'"', '\\', '\n', '\t', '\x01'}) {
            base::String s = base_s;
            s[pos] = special;
            base::JsonWriter w;
            w.write_string(s.view());
            base::JsonReader r(w.view());
            base::String out;
            ASSERT_TRUE(r.read_string(out)) << "pos=" << pos << " ch=" << static_cast<int>(special);
            EXPECT_EQ(out, s);

            base::JsonReader sr(w.view());
            ASSERT_TRUE(sr.skip_value());
            ASSERT_TRUE(sr.expect_eof());
        }

        // escape_slash and escape_del at every alignment offset.
        {
            base::String s = base_s;
            s[pos] = '/';
            base::JsonWriter w_no;
            w_no.write_string(s.view());
            EXPECT_FALSE(w_no.view().contains("\\/"));

            base::JsonWriter w_yes({.escape_slash = true});
            w_yes.write_string(s.view());
            EXPECT_TRUE(w_yes.view().contains("\\/"));
            base::JsonReader r(w_yes.view());
            base::String out;
            ASSERT_TRUE(r.read_string(out));
            EXPECT_EQ(out, s);
        }
        {
            base::String s = base_s;
            s[pos] = '\x7F';
            base::JsonWriter w_no;
            w_no.write_string(s.view());
            EXPECT_FALSE(w_no.view().contains("\\u007f"));

            base::JsonWriter w_yes({.escape_del = true});
            w_yes.write_string(s.view());
            EXPECT_TRUE(w_yes.view().contains("\\u007f"));
            base::JsonReader r(w_yes.view());
            base::String out;
            ASSERT_TRUE(r.read_string(out));
            EXPECT_EQ(out, s);
        }

        // Raw unescaped control char rejected at exact offset in both read_string and skip_value.
        {
            base::String raw = base::String("\"") + base_s + "\"";
            raw[pos + 1] = '\x07';
            base::JsonReader r(raw.view());
            base::String out;
            EXPECT_FALSE(r.read_string(out));
            EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidString);
            EXPECT_EQ(r.error().offset, pos + 1);

            base::JsonReader sr(raw.view());
            EXPECT_FALSE(sr.skip_value());
            EXPECT_EQ(sr.error().code, base::JsonErrorCode::InvalidString);
            EXPECT_EQ(sr.error().offset, pos + 1);
        }

        // Valid UTF-8 multibyte sequence at every alignment offset.
        {
            base::String s = base_s.substr(0, pos) + "\xC3\xA9\xF0\x9F\x98\x80" + base_s.substr(pos);
            base::String raw = base::String("\"") + s + "\"";
            base::JsonReader r(raw.view());
            base::String out;
            ASSERT_TRUE(r.read_string(out)) << "pos=" << pos;
            EXPECT_EQ(out, s);
            EXPECT_TRUE(r.expect_eof());

            base::JsonWriter w;
            w.write_string(s.view());
            EXPECT_EQ(w.view(), raw.view());
        }

        // Invalid UTF-8 at every alignment offset rejected at exact offset and repaired by writer.
        {
            base::String s = base_s;
            s[pos] = '\xFF';
            base::String raw = base::String("\"") + s + "\"";
            base::JsonReader r(raw.view());
            base::String out;
            EXPECT_FALSE(r.read_string(out));
            EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidUtf8);
            EXPECT_EQ(r.error().offset, pos + 1);

            base::JsonWriter w;
            w.write_string(s.view());
            EXPECT_TRUE(base::is_valid_utf8(w.view()));
            base::JsonReader rt(w.view());
            ASSERT_TRUE(rt.read_string(out));
            EXPECT_EQ(out, base_s.substr(0, pos) + "\xEF\xBF\xBD" + base_s.substr(pos + 1));
        }
    }

    // SWAR skip_ws across space runs 0..25 and mixed whitespace.
    for (base::usize spaces = 0; spaces <= 25; ++spaces) {
        base::String doc(spaces, ' ');
        doc.append("42");
        doc.append(spaces, ' ');
        base::JsonReader r(doc.view());
        base::i64 v = 0;
        ASSERT_TRUE(r.read_i64(v)) << "spaces=" << spaces;
        EXPECT_EQ(v, 42);
        EXPECT_TRUE(r.expect_eof());
    }
    {
        base::JsonReader r("\n                \t        \r\n   true   ");
        bool b = false;
        ASSERT_TRUE(r.read_bool(b));
        EXPECT_TRUE(b);
        EXPECT_TRUE(r.expect_eof());
    }
}

TEST(JsonLargeObjectTest, Wide5000KeyObjectsDedupAlreadySortedAndHashEqual) {
    constexpr int kKeys = 5000;

    // 1. Wide 5,000-key unsorted object with duplicate keys (must preserve first-seen order & last-wins value).
    {
        base::JsonWriter w;
        w.begin_object();
        // Emit keys in reversed order k4999..k0000, then overwrite every 10th key at the end.
        for (int i = kKeys - 1; i >= 0; --i) {
            w.key(base::format("k{:04d}", i));
            w.write_int(i);
        }
        for (int i = 0; i < kKeys; i += 10) {
            w.key(base::format("k{:04d}", i));
            w.write_int(i + 100000);
        }
        w.end_object();

        auto parsed_unsorted = base::parse_json(w.view());
        ASSERT_TRUE(parsed_unsorted.has_value());
        EXPECT_FALSE(parsed_unsorted->is_sorted_object());
        ASSERT_EQ(parsed_unsorted->size(), static_cast<base::usize>(kKeys));
        const auto *entries = parsed_unsorted->as_object().data();
        for (int idx = 0; idx < kKeys; ++idx) {
            const int orig = (kKeys - 1) - idx;
            EXPECT_EQ(entries[idx].first, base::format("k{:04d}", orig));
            const base::i64 expected = (orig % 10 == 0) ? static_cast<base::i64>(orig + 100000) : static_cast<base::i64>(orig);
            EXPECT_EQ(entries[idx].second.as_i64(), expected);
        }

        // Same stream parsed with sort_keys = true: strictly ascending with last-wins values.
        auto parsed_sorted = base::parse_json(w.view(), {.sort_keys = true});
        ASSERT_TRUE(parsed_sorted.has_value());
        EXPECT_TRUE(parsed_sorted->is_sorted_object());
        ASSERT_EQ(parsed_sorted->size(), static_cast<base::usize>(kKeys));
        const auto *sentries = parsed_sorted->as_object().data();
        for (int i = 0; i < kKeys; ++i) {
            EXPECT_EQ(sentries[i].first, base::format("k{:04d}", i));
            const base::i64 expected = (i % 10 == 0) ? static_cast<base::i64>(i + 100000) : static_cast<base::i64>(i);
            EXPECT_EQ(sentries[i].second.as_i64(), expected);
        }

        // Unordered equality between wide unsorted and wide sorted (exercises O(N) hash equality > 32 keys).
        EXPECT_TRUE(base::json_equal(*parsed_unsorted, *parsed_sorted, false));
        EXPECT_TRUE(*parsed_unsorted == *parsed_sorted);
        EXPECT_FALSE(base::json_equal(*parsed_unsorted, *parsed_sorted, true));
    }

    // 2. Already-sorted fast path in sort_keys(): zero reallocation when keys are already strictly ascending.
    {
        base::JsonObject obj = base::JsonObject::unsorted();
        obj.reserve(static_cast<base::usize>(kKeys));
        for (int i = 0; i < kKeys; ++i) {
            obj.push_back(base::format("k{:04d}", i), i);
        }
        EXPECT_FALSE(obj.is_sorted());
        const auto *before_ptr = obj.data();
        obj.sort_keys();
        EXPECT_TRUE(obj.is_sorted());
        EXPECT_EQ(obj.data(), before_ptr);
        EXPECT_EQ(obj.size(), static_cast<base::usize>(kKeys));
        EXPECT_EQ(obj.find_value("k2500")->as_i64(), 2500);
    }

    // 3. Large unsorted json_equal (> 64 keys): equal, value mismatch, key mismatch, and raw duplicate mismatch.
    {
        constexpr int kN = 128;
        base::Json a = base::Json::object();
        base::Json b = base::Json::object();
        a.as_object().reserve(kN);
        b.as_object().reserve(kN);
        for (int i = 0; i < kN; ++i) {
            a.as_object().push_back(base::format("field_{:03d}", i), i * 3);
        }
        for (int i = kN - 1; i >= 0; --i) {
            b.as_object().push_back(base::format("field_{:03d}", i), i * 3);
        }
        EXPECT_TRUE(base::json_equal(a, b, false));
        EXPECT_FALSE(base::json_equal(a, b, true));

        // Value mismatch on one key.
        b["field_077"] = -1;
        EXPECT_FALSE(base::json_equal(a, b, false));
        b["field_077"] = 77 * 3;
        EXPECT_TRUE(base::json_equal(a, b, false));

        // Key mismatch (same size).
        ASSERT_TRUE(b.as_object().erase("field_000"));
        b["field_999"] = 0;
        EXPECT_FALSE(base::json_equal(a, b, false));

        // Duplicate key in LHS vs distinct keys in RHS of equal size must NOT compare equal.
        base::Json dup_lhs = base::Json::object();
        dup_lhs.as_object().reserve(kN);
        dup_lhs.as_object().push_back("field_001", 3);
        for (int i = 1; i < kN; ++i) {
            dup_lhs.as_object().push_back(base::format("field_{:03d}", i), i * 3);
        }
        EXPECT_EQ(dup_lhs.size(), a.size());
        EXPECT_FALSE(base::json_equal(dup_lhs, a, false));
        EXPECT_FALSE(base::json_equal(a, dup_lhs, false));
    }
}

TEST(JsonBoundaryTest, SinglePassIntegersAndTwoDigitDecimalFormatting) {
    // Exact DOM type classification on 64-bit integer boundaries.
    {
        auto p_min = base::parse_json("-9223372036854775808");
        ASSERT_TRUE(p_min.has_value());
        EXPECT_TRUE(p_min->is_int());
        EXPECT_EQ(p_min->as_i64(), std::numeric_limits<base::i64>::min());

        auto p_max = base::parse_json("9223372036854775807");
        ASSERT_TRUE(p_max.has_value());
        EXPECT_TRUE(p_max->is_int());
        EXPECT_EQ(p_max->as_i64(), std::numeric_limits<base::i64>::max());

        auto p_i64_over = base::parse_json("9223372036854775808");
        ASSERT_TRUE(p_i64_over.has_value());
        EXPECT_TRUE(p_i64_over->is_uint());
        EXPECT_EQ(p_i64_over->as_u64(), 9223372036854775808ULL);

        auto p_u64_max = base::parse_json("18446744073709551615");
        ASSERT_TRUE(p_u64_max.has_value());
        EXPECT_TRUE(p_u64_max->is_uint());
        EXPECT_EQ(p_u64_max->as_u64(), std::numeric_limits<base::u64>::max());

        auto p_u64_over = base::parse_json("18446744073709551616");
        ASSERT_TRUE(p_u64_over.has_value());
        EXPECT_TRUE(p_u64_over->is_double());
        EXPECT_EQ(p_u64_over->as_f64(), 18446744073709551616.0);

        auto p_i64_under = base::parse_json("-9223372036854775809");
        ASSERT_TRUE(p_i64_under.has_value());
        EXPECT_TRUE(p_i64_under->is_double());
        EXPECT_EQ(p_i64_under->as_f64(), -9223372036854775808.0);

        auto p_neg_zero = base::parse_json("-0");
        ASSERT_TRUE(p_neg_zero.has_value());
        EXPECT_TRUE(p_neg_zero->is_int());
        EXPECT_EQ(p_neg_zero->as_i64(), 0);

        auto p_neg_zero_f = base::parse_json("-0.0");
        ASSERT_TRUE(p_neg_zero_f.has_value());
        EXPECT_TRUE(p_neg_zero_f->is_double());
        EXPECT_EQ(p_neg_zero_f->as_f64(), 0.0);
        EXPECT_TRUE(std::signbit(p_neg_zero_f->as_f64()));

        // Negative zero rejected by read_u64, accepted by read_i64.
        base::JsonReader ru("-0");
        base::u64 uv = 1;
        EXPECT_FALSE(ru.read_u64(uv));
        EXPECT_EQ(ru.error().code, base::JsonErrorCode::NumberOutOfRange);
    }

    // 2-digit decimal formatting table across 0..105, powers of 10, and signed/unsigned extremes.
    {
        for (int v = -105; v <= 105; ++v) {
            base::JsonWriter w;
            w.write_int(v);
            EXPECT_EQ(w.view(), base::format("{}", v));
        }
        base::u64 p10 = 1;
        for (int exp = 0; exp < 20; ++exp) {
            base::JsonWriter w;
            w.write_u64(p10);
            base::JsonReader r(w.view());
            base::u64 parsed = 0;
            ASSERT_TRUE(r.read_u64(parsed));
            EXPECT_EQ(parsed, p10);
            if (exp < 19) p10 *= 10ULL;
        }
    }
}

} // namespace
