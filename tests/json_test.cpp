#include <base/json.h>

#include <cfenv>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <base/algo.h>
#include <base/thread.h>
#include <base/vec.h>
#include <gtest/gtest.h>

namespace {

static_assert(sizeof(base::Json) == 32 && alignof(base::Json) == 8);
static_assert(sizeof(base::JsonRef) == 8 && alignof(base::JsonRef) == 8);
static_assert(base::is_trivially_copyable_v<base::JsonRef>);
static_assert(sizeof(base::JsonArray) == 24 && alignof(base::JsonArray) == 8);
static_assert(sizeof(base::JsonObject) == 24 && alignof(base::JsonObject) == 8);
static_assert(!base::is_base_of_v<base::Vec<base::Json>, base::JsonArray>);
static_assert(base::TriviallyRelocatable<base::Json>);
static_assert(base::TriviallyRelocatable<base::JsonRef>);
static_assert(base::TriviallyRelocatable<base::JsonArray>);
static_assert(base::TriviallyRelocatable<base::JsonObject>);
static_assert(base::TriviallyRelocatable<base::Pair<base::String, base::Json>>);
static_assert(!base::TriviallyRelocatable<base::JsonWriter>);
static_assert(base::is_copy_assignable_v<base::Json> && base::is_nothrow_move_assignable_v<base::Json>);
static_assert(base::is_copy_assignable_v<base::JsonArray> && base::is_nothrow_move_assignable_v<base::JsonArray>);
static_assert(base::is_copy_assignable_v<base::JsonObject> && base::is_nothrow_move_assignable_v<base::JsonObject>);
static_assert(!base::is_constructible_v<base::JsonObject, bool>);

// Constexpr empty default construction & constant destruction (required for constexpr reflection exemplars).
inline constexpr base::Json kConstexprNullJson{};
inline constexpr base::Json kConstexprNullptrJson(nullptr);
inline constexpr base::Json kConstexprBoolJson(true);
inline constexpr base::Json kConstexprIntJson(-42);
inline constexpr base::Json kConstexprUintJson(42u);
inline constexpr base::Json kConstexprDoubleJson(3.5);
inline constexpr base::JsonArray kConstexprEmptyArray{};
inline constexpr base::JsonObject kConstexprEmptyObject{};
inline constexpr base::JsonObject kConstexprSortedObject = base::JsonObject::sorted();
inline constexpr base::JsonRef kConstexprMissingRef{};
static_assert(kConstexprNullJson.is_null());
static_assert(kConstexprNullptrJson.is_null());
static_assert(kConstexprBoolJson.is_bool());
static_assert(kConstexprIntJson.is_int());
static_assert(kConstexprUintJson.is_uint());
static_assert(kConstexprDoubleJson.is_double());
static_assert(kConstexprEmptyArray.empty() && kConstexprEmptyArray.size() == 0);
static_assert(kConstexprEmptyObject.empty() && !kConstexprEmptyObject.is_sorted());
static_assert(kConstexprSortedObject.empty() && kConstexprSortedObject.is_sorted());
static_assert(kConstexprMissingRef.is_missing() && !kConstexprMissingRef.exists() && !static_cast<bool>(kConstexprMissingRef));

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

// Total Json API: subscript returns non-mutating JsonRef; unchecked as_*() and mutating shorthands are removed.
static_assert(base::SameAs<decltype(base::declval<const base::Json &>()["k"]), base::JsonRef>);
static_assert(base::SameAs<decltype(base::declval<const base::Json &>()[base::StrView("k")]), base::JsonRef>);
static_assert(base::SameAs<decltype(base::declval<const base::Json &>()[0]), base::JsonRef>);
static_assert(base::SameAs<decltype(base::declval<base::Json &>()["k"]), base::JsonRef>);
static_assert(base::SameAs<decltype(base::declval<base::Json &>()[0]), base::JsonRef>);

template <class T>
concept HasAsBool = requires(const T &j) { j.as_bool(); };
template <class T>
concept HasAsI64 = requires(const T &j) { j.as_i64(); };
template <class T>
concept HasAsU64 = requires(const T &j) { j.as_u64(); };
template <class T>
concept HasAsF64 = requires(const T &j) { j.as_f64(); };
template <class T>
concept HasAsStr = requires(const T &j) { j.as_str(); };
template <class T>
concept HasAsString = requires(const T &j) { j.as_string(); };
template <class T>
concept HasAsArray = requires(const T &j) { j.as_array(); };
template <class T>
concept HasAsObject = requires(const T &j) { j.as_object(); };
template <class T>
concept HasJsonSet = requires(T &j) { j.set("k", 1); };
template <class T>
concept HasJsonPushBack = requires(T &j) { j.push_back(1); };
template <class T>
concept HasAssignableKeySubscript = requires(T &j) { j["k"] = 1; };
template <class T>
concept HasAssignableKeyJsonSubscript = requires(T &j) { j["x"] = base::Json(42); };
template <class T>
concept HasAssignableKeyNullptrSubscript = requires(T &j) { j["x"] = nullptr; };
template <class T>
concept HasAssignableKeyRefSubscript = requires(T &j) { j["x"] = j["y"]; };
template <class T>
concept HasAssignableIndexSubscript = requires(T &j) { j[0] = 1; };
template <class T>
concept HasAssignableIndexJsonSubscript = requires(T &j) { j[0] = base::Json(1); };
template <class T>
concept HasRvalueRef = requires(T &&j) { base::move(j).ref(); };
template <class T>
concept HasTryIntBool = requires(const T &j) { j.template try_int<bool>(); };

static_assert(!HasAsBool<base::Json>);
static_assert(!HasAsI64<base::Json>);
static_assert(!HasAsU64<base::Json>);
static_assert(!HasAsF64<base::Json>);
static_assert(!HasAsStr<base::Json>);
static_assert(!HasAsString<base::Json>);
static_assert(!HasAsArray<base::Json>);
static_assert(!HasAsObject<base::Json>);
static_assert(!HasJsonSet<base::Json>);
static_assert(!HasJsonPushBack<base::Json>);
static_assert(!HasAssignableKeySubscript<base::Json>);
static_assert(!HasAssignableKeyJsonSubscript<base::Json>);
static_assert(!HasAssignableKeyNullptrSubscript<base::Json>);
static_assert(!HasAssignableKeyRefSubscript<base::Json>);
static_assert(!HasAssignableIndexSubscript<base::Json>);
static_assert(!HasAssignableIndexJsonSubscript<base::Json>);
static_assert(!HasRvalueRef<base::Json>);
static_assert(!base::is_constructible_v<base::JsonRef, base::Json &&>);
static_assert(!base::is_constructible_v<base::JsonRef, const base::Json &&>);
static_assert(!base::is_convertible_v<base::Json &&, base::JsonRef>);
static_assert(base::is_copy_assignable_v<base::JsonRef> && base::is_move_assignable_v<base::JsonRef>);
static_assert(!HasTryIntBool<base::Json>);
static_assert(!HasTryIntBool<base::JsonRef>);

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
    base::String long_line = base::String::repeated(' ', 220);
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
    EXPECT_EQ((*ok)["k"].try_i64(), base::Optional<base::i64>(1));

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
        base::String long_raw = base::String::repeated('x', 64);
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
        EXPECT_EQ((*note)["type"].try_str(), base::Optional<base::StrView>("note"));
        EXPECT_EQ((*note)["pitch"].try_i64(), base::Optional<base::i64>(60));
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
        EXPECT_EQ(roundtrip->try_str(), base::Optional<base::StrView>("\xEF\xBF\xBD"));

        base::JsonObject bad_obj;
        bad_obj["k\xFF"] = "v\xE2\x82!";
        const base::String dumped_obj = base::dump_json(base::Json(base::move(bad_obj)));
        EXPECT_EQ(dumped_obj, "{\"k\xEF\xBF\xBD\":\"v\xEF\xBF\xBD!\"}");
        EXPECT_TRUE(base::is_valid_utf8(dumped_obj));
        auto rt_obj = base::parse_json(dumped_obj);
        ASSERT_TRUE(rt_obj.has_value());
        EXPECT_EQ((*rt_obj)["k\xEF\xBF\xBD"].try_str(), base::Optional<base::StrView>("v\xEF\xBF\xBD!"));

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
        base::JsonRef cur = parsed->ref();
        for (int i = 0; i < 40; ++i) {
            ASSERT_TRUE(cur.is_array());
            cur = cur[0];
        }
        EXPECT_EQ(cur.try_i64(), base::Optional<base::i64>(99));
    }

    // Self-aliasing write_string / write_raw / key when separator triggers reallocation.
    {
        auto pad_to_exact_cap = [](base::StrBuf &buf) {
            // Ensure heap buffer is filled right to capacity so the next pushed byte reallocates.
            if (buf.size() <= base::String::sso_capacity) {
                buf.append_repeated(' ', base::String::sso_capacity + 1 - buf.size());
            }
            const base::usize rem = buf.str().capacity() - buf.size();
            if (rem > 0) buf.append_repeated(' ', rem);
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
            const base::Optional<base::usize> raw_start = w.view().find('1');
            ASSERT_TRUE(raw_start.has_value());
            w.write_raw(w.view().substr(*raw_start, 1));
            w.end_array();

            auto parsed = base::parse_json(w.view());
            ASSERT_TRUE(parsed.has_value()) << w.view().data();
            ASSERT_EQ(parsed->size(), 3u);
            EXPECT_EQ((*parsed)[0].try_i64(), base::Optional<base::i64>(1));
            EXPECT_EQ((*parsed)[1].try_str(), base::Optional<base::StrView>(snap_before_str.view()));
            EXPECT_EQ((*parsed)[2].try_i64(), base::Optional<base::i64>(1));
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
            const base::Optional<base::usize> digit_pos = w.view().find('7');
            ASSERT_TRUE(digit_pos.has_value());
            w.write_raw(w.view().substr(*digit_pos, 1));
            w.end_object();

            auto parsed = base::parse_json(w.view());
            ASSERT_TRUE(parsed.has_value()) << w.view().data();
            EXPECT_EQ((*parsed)["seed"].try_i64(), base::Optional<base::i64>(7));
            EXPECT_EQ((*parsed)[expected_key.view()].try_str(), base::Optional<base::StrView>(expected_val.view()));
            EXPECT_EQ((*parsed)["raw"].try_i64(), base::Optional<base::i64>(7));
        }
    }
}

TEST(JsonWriterTest, SortKeysOption) {
    base::JsonObject inner_a;
    inner_a["d"] = 4;
    inner_a["b"] = 2;
    inner_a["c"] = 3;

    base::JsonObject m_obj;
    m_obj["beta"] = true;
    m_obj["alpha"] = false;
    base::JsonArray m_arr;
    m_arr.push_back(base::Json(base::move(m_obj)));

    base::JsonObject nested_obj;
    nested_obj["z"] = 1;
    nested_obj["a"] = base::Json(base::move(inner_a));
    nested_obj["m"] = base::Json(base::move(m_arr));
    base::Json nested(base::move(nested_obj));

    EXPECT_EQ(base::dump_json(nested), R"({"z":1,"a":{"d":4,"b":2,"c":3},"m":[{"beta":true,"alpha":false}]})");
    EXPECT_EQ(base::dump_json(nested, {.sort_keys = true}), R"({"a":{"b":2,"c":3,"d":4},"m":[{"alpha":false,"beta":true}],"z":1})");
    // Original DOM remains unsorted.
    EXPECT_FALSE(nested.is_sorted_object());
    ASSERT_NE(nested.try_object(), nullptr);
    EXPECT_EQ(nested.try_object()->data()[0].first, "z");

    // > 16 keys exercises SmallVec<usize, 16> heap spill in write_dom sort_keys path.
    base::JsonObject wide_obj;
    for (int i = 19; i >= 0; --i) {
        wide_obj[base::format("k{:02d}", i)] = i;
    }
    const base::String sorted_wide = base::dump_json(base::Json(base::move(wide_obj)), {.sort_keys = true});
    auto parsed = base::parse_json(sorted_wide);
    ASSERT_TRUE(parsed.has_value());
    ASSERT_EQ(parsed->size(), 20u);
    ASSERT_NE(parsed->try_object(), nullptr);
    for (base::usize i = 0; i < 20; ++i) {
        EXPECT_EQ(parsed->try_object()->data()[i].first, base::format("k{:02d}", i));
        EXPECT_EQ(parsed->try_object()->data()[i].second.try_i64(), base::Optional<base::i64>(static_cast<base::i64>(i)));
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
    EXPECT_EQ(j_zero.i64_or(-1), 0);
    EXPECT_EQ(j_zero.u64_or(99), 0u);
    EXPECT_EQ(j_zero.f64_or(-1.0), 0.0);

    base::Json j_i8(static_cast<base::i8>(-5));
    base::Json j_u8(static_cast<base::u8>(200));
    EXPECT_TRUE(j_i8.is_int() && j_i8.try_i64() == base::Optional<base::i64>(-5));
    EXPECT_TRUE(j_u8.is_uint() && j_u8.try_u64() == base::Optional<base::u64>(200u));

    base::Json j_neg(-42);
    EXPECT_TRUE(j_neg.is_int());
    EXPECT_EQ(j_neg.try_i64(), base::Optional<base::i64>(-42));
    EXPECT_FALSE(j_neg.try_u64().has_value());
    EXPECT_EQ(j_neg.u64_or(99), 99u);
    EXPECT_EQ(j_neg.try_f64(), base::Optional<base::f64>(-42.0));

    base::Json j_uint(std::numeric_limits<base::u64>::max());
    EXPECT_TRUE(j_uint.is_uint());
    ASSERT_TRUE(j_uint.try_u64().has_value());
    EXPECT_EQ(*j_uint.try_u64(), std::numeric_limits<base::u64>::max());
    EXPECT_FALSE(j_uint.try_i64().has_value());
    EXPECT_EQ(j_uint.i64_or(-7), -7);

    base::Json j_dbl(3.5);
    EXPECT_TRUE(j_dbl.is_double() && j_dbl.is_number());
    ASSERT_TRUE(j_dbl.try_f64().has_value());
    EXPECT_EQ(*j_dbl.try_f64(), 3.5);
    EXPECT_FALSE(j_dbl.try_i64().has_value());
    EXPECT_FALSE(j_dbl.try_u64().has_value());
    EXPECT_EQ(j_dbl.f64_or(-1.0), 3.5);
    EXPECT_EQ(j_dbl.i64_or(-1), -1);
    EXPECT_EQ(j_dbl.u64_or(99), 99u);

    base::Json j_whole_dbl(42.0);
    EXPECT_EQ(j_whole_dbl.try_i64(), base::Optional<base::i64>(42));
    EXPECT_EQ(j_whole_dbl.try_u64(), base::Optional<base::u64>(42u));
    EXPECT_EQ(j_whole_dbl.i64_or(-1), 42);
    EXPECT_EQ(j_whole_dbl.u64_or(99), 42u);

    base::Json j_str_lit("hello");
    base::Json j_str_sv(base::StrView("world"));
    base::Json j_str_std(std::string("std-str"));
    base::Json j_str_stdsv(std::string_view("std-sv"));
    EXPECT_TRUE(j_str_lit.is_string() && j_str_lit.size() == 5 && !j_str_lit.empty());
    EXPECT_EQ(j_str_lit.str_or("fallback"), "hello");
    ASSERT_TRUE(j_str_lit.try_str().has_value());
    EXPECT_EQ(*j_str_lit.try_str(), "hello");
    ASSERT_NE(j_str_lit.try_string(), nullptr);
    EXPECT_EQ(*j_str_lit.try_string(), "hello");
    EXPECT_FALSE(j_zero.try_str().has_value());
    EXPECT_EQ(j_zero.try_string(), nullptr);
    EXPECT_EQ(j_str_sv.try_str(), base::Optional<base::StrView>("world"));
    EXPECT_EQ(j_str_std.try_str(), base::Optional<base::StrView>("std-str"));
    EXPECT_EQ(j_str_stdsv.try_str(), base::Optional<base::StrView>("std-sv"));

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

    ASSERT_NE(j_str_lit.try_string(), nullptr);
    j_str_lit.try_string()->append("!");
    EXPECT_EQ(j_str_lit.try_str(), base::Optional<base::StrView>("hello!"));
    const base::Json &const_str = j_str_lit;
    ASSERT_NE(const_str.try_string(), nullptr);
    EXPECT_EQ(*const_str.try_string(), "hello!");

    // Empty arrays and objects live inline inside Json::Storage with zero heap allocation.
    const base::Json empty_arr = base::Json::array();
    const base::Json empty_obj = base::Json::object();
    const base::Json empty_sorted = base::Json::sorted_object();
    EXPECT_TRUE(empty_arr.is_array() && empty_arr.empty() && empty_arr.size() == 0);
    ASSERT_NE(empty_arr.try_array(), nullptr);
    EXPECT_EQ(empty_arr.try_array()->data(), nullptr);
    EXPECT_EQ(empty_arr.try_array()->capacity(), 0u);
    EXPECT_EQ(empty_arr.try_object(), nullptr);
    EXPECT_TRUE(empty_obj.is_object() && !empty_obj.is_sorted_object() && empty_obj.empty());
    ASSERT_NE(empty_obj.try_object(), nullptr);
    EXPECT_EQ(empty_obj.try_object()->data(), nullptr);
    EXPECT_EQ(empty_obj.try_object()->capacity(), 0u);
    EXPECT_EQ(empty_obj.try_array(), nullptr);
    EXPECT_TRUE(empty_sorted.is_object() && empty_sorted.is_sorted_object() && empty_sorted.empty());
    ASSERT_NE(empty_sorted.try_object(), nullptr);
    EXPECT_TRUE(empty_sorted.try_object()->is_sorted());
    EXPECT_EQ(empty_sorted.try_object()->data(), nullptr);
    EXPECT_EQ(empty_sorted.try_object()->capacity(), 0u);

    const base::Json copied_empty_arr = empty_arr;
    const base::Json copied_empty_sorted = empty_sorted;
    EXPECT_EQ(copied_empty_arr.try_array()->data(), nullptr);
    EXPECT_EQ(copied_empty_sorted.try_object()->data(), nullptr);
    EXPECT_TRUE(copied_empty_sorted.is_sorted_object());

    // Parsed empty containers also stay zero-alloc.
    auto parsed_empty_arr = base::parse_json("[]");
    auto parsed_empty_obj = base::parse_json("{}", {.sort_keys = true});
    ASSERT_TRUE(parsed_empty_arr.has_value() && parsed_empty_obj.has_value());
    EXPECT_EQ(parsed_empty_arr->try_array()->data(), nullptr);
    EXPECT_EQ(parsed_empty_obj->try_object()->data(), nullptr);
    EXPECT_TRUE(parsed_empty_obj->is_sorted_object());

    // Explicit object/array construction + set/find/try_object/try_array accessors.
    base::JsonObject obj_builder;
    obj_builder["x"] = 10;
    obj_builder.set("y", 20);
    base::Json obj(base::move(obj_builder));
    EXPECT_TRUE(obj.is_object() && !obj.is_sorted_object());
    EXPECT_EQ(obj["x"].try_i64(), base::Optional<base::i64>(10));
    EXPECT_EQ(obj["y"].try_i64(), base::Optional<base::i64>(20));
    EXPECT_TRUE(obj.contains("x"));
    EXPECT_FALSE(obj.contains("missing"));
    EXPECT_EQ(obj.find("missing"), nullptr);
    ASSERT_NE(obj.try_object(), nullptr);
    EXPECT_EQ(obj.try_object()->find_value("y")->try_i64(), base::Optional<base::i64>(20));
    EXPECT_EQ(obj.try_object()->find_value("missing"), nullptr);

    const base::Json &const_obj = obj;
    ASSERT_NE(const_obj.find("x"), nullptr);
    EXPECT_EQ(const_obj.find("x")->try_i64(), base::Optional<base::i64>(10));
    EXPECT_EQ(const_obj.find("missing"), nullptr);
    ASSERT_NE(const_obj.try_object(), nullptr);
    EXPECT_EQ(const_obj.try_object()->find_value("x")->try_i64(), base::Optional<base::i64>(10));

    base::JsonArray arr_builder;
    arr_builder.push_back(1);
    arr_builder.push_back("two");
    base::Json arr(base::move(arr_builder));
    ASSERT_NE(arr.try_array(), nullptr);
    arr.try_array()->emplace_back(true);
    EXPECT_TRUE(arr.is_array() && arr.size() == 3);
    EXPECT_EQ(arr[0].try_i64(), base::Optional<base::i64>(1));
    EXPECT_EQ(arr[1].try_str(), base::Optional<base::StrView>("two"));
    EXPECT_EQ(arr[2].try_bool(), base::Optional<bool>(true));
    EXPECT_EQ(arr.try_array()->front().try_i64(), base::Optional<base::i64>(1));
    EXPECT_EQ(arr.try_array()->back().try_bool(), base::Optional<bool>(true));
    EXPECT_EQ(arr.try_array()->get(1)->try_str(), base::Optional<base::StrView>("two"));
    EXPECT_EQ(arr.try_array()->get(99), nullptr);
    arr.try_array()->pop_back();
    EXPECT_EQ(arr.size(), 2u);
}

TEST(JsonDomTest, AliasingSafeSelfAssignment) {
    // Copy-assign child object back into parent.
    {
        base::JsonArray nums;
        nums.push_back(1);
        nums.push_back(2);
        base::JsonObject child;
        child["name"] = "deep-heap-string-exceeding-23-byte-sso-buffer";
        child["nums"] = base::Json(base::move(nums));
        base::JsonObject root_obj;
        root_obj["child"] = base::Json(base::move(child));
        root_obj["other"] = "discarded";
        base::Json root(base::move(root_obj));

        root = *root.find("child");
        EXPECT_TRUE(root.is_object());
        EXPECT_EQ(root["name"].try_str(), base::Optional<base::StrView>("deep-heap-string-exceeding-23-byte-sso-buffer"));
        EXPECT_EQ(root["nums"][1].try_i64(), base::Optional<base::i64>(2));
        EXPECT_FALSE(root.contains("other"));
    }

    // Move-assign child object back into parent via find().
    {
        base::JsonObject child;
        child["payload"] = "move-heap-string-exceeding-23-byte-sso-buffer";
        child["flag"] = true;
        base::JsonObject root_obj;
        root_obj["child"] = base::Json(base::move(child));
        root_obj["sibling"] = 999;
        base::Json root(base::move(root_obj));

        root = base::move(*root.find("child"));
        EXPECT_TRUE(root.is_object());
        EXPECT_EQ(root["payload"].try_str(), base::Optional<base::StrView>("move-heap-string-exceeding-23-byte-sso-buffer"));
        EXPECT_EQ(root["flag"].try_bool(), base::Optional<bool>(true));
        EXPECT_FALSE(root.contains("sibling"));
    }

    // Move-assign array element back into parent array via try_array()[0].
    {
        base::JsonArray inner;
        inner.push_back("nested-long-string-exceeding-sso-threshold");
        base::JsonArray arr_builder;
        arr_builder.push_back(base::Json(base::move(inner)));
        arr_builder.push_back(42);
        base::Json arr(base::move(arr_builder));

        arr = base::move((*arr.try_array())[0]);
        EXPECT_TRUE(arr.is_array() && arr.size() == 1);
        EXPECT_EQ(arr[0].try_str(), base::Optional<base::StrView>("nested-long-string-exceeding-sso-threshold"));
    }

    // Assign parent copy into its own child: RHS copies original root before LHS inserts "self" (no spurious "self": null).
    {
        base::JsonObject root_obj;
        root_obj["a"] = 1;
        root_obj["msg"] = "original-root-heap-string-exceeding-sso-buffer";
        base::Json root(base::move(root_obj));
        const base::Json expected_snapshot = root;
        (*root.try_object())["self"] = root;
        EXPECT_EQ(*root.find("self"), expected_snapshot);
        EXPECT_FALSE(root["self"].contains("self"));
        EXPECT_EQ(root["self"].size(), 2u);
        EXPECT_EQ(root["self"]["a"].try_i64(), base::Optional<base::i64>(1));
        EXPECT_EQ(root["self"]["msg"].try_str(), base::Optional<base::StrView>("original-root-heap-string-exceeding-sso-buffer"));

        base::JsonArray arr;
        arr.push_back("element-long-string-exceeding-sso-capacity");
        arr.push_back(arr[0]);
        EXPECT_EQ(arr.size(), 2u);
        EXPECT_EQ(arr[0], arr[1]);
    }

    // Full-capacity JsonObject: obj["new"] = obj["old"] triggers reallocation on LHS after RHS by-value copy.
    for (bool sorted : {false, true}) {
        base::JsonObject obj = sorted ? base::JsonObject::sorted() : base::JsonObject::unsorted();
        obj["old"] = "heap-string-value-exceeding-23-byte-sso-buffer";
        const base::usize cap = obj.capacity();
        ASSERT_GT(cap, 0u);
        for (base::usize i = 1; i < cap; ++i) {
            obj[base::format("pad_{:02d}", i)] = base::format("sibling-heap-payload-{:02d}-exceeding-sso", i);
        }
        ASSERT_EQ(obj.size(), obj.capacity());
        obj["new"] = obj["old"];
        EXPECT_EQ(obj.size(), cap + 1);
        EXPECT_EQ(obj["old"].try_str(), base::Optional<base::StrView>("heap-string-value-exceeding-23-byte-sso-buffer"));
        EXPECT_EQ(obj["new"].try_str(), base::Optional<base::StrView>("heap-string-value-exceeding-23-byte-sso-buffer"));
    }

    // Full-capacity JsonArray: emplace_back() = arr[0] and push_back(arr[0]) survive reallocation without UAF.
    {
        base::JsonArray arr;
        arr.push_back("array-element-0-long-heap-string-exceeding-sso");
        const base::usize cap = arr.capacity();
        ASSERT_GT(cap, 0u);
        for (base::usize i = 1; i < cap; ++i) {
            arr.push_back(base::format("array-pad-{:02d}-long-heap-string-exceeding-sso", i));
        }
        ASSERT_EQ(arr.size(), arr.capacity());
        arr.emplace_back() = arr[0];
        EXPECT_EQ(arr.size(), cap + 1);
        EXPECT_EQ(arr[0].try_str(), base::Optional<base::StrView>("array-element-0-long-heap-string-exceeding-sso"));
        EXPECT_EQ(arr[cap].try_str(), base::Optional<base::StrView>("array-element-0-long-heap-string-exceeding-sso"));

        while (arr.size() < arr.capacity()) {
            arr.push_back(0);
        }
        const base::usize full_cap = arr.capacity();
        arr.push_back(arr[0]);
        EXPECT_EQ(arr.size(), full_cap + 1);
        EXPECT_EQ(arr[full_cap].try_str(), base::Optional<base::StrView>("array-element-0-long-heap-string-exceeding-sso"));
    }

    // Copy-assign and move-assign nested JsonArray directly via try_array() ([[1, "nested"]]).
    {
        base::JsonArray inner;
        inner.push_back(1);
        inner.push_back("nested-copy-heap-string-exceeding-23-byte-sso");
        base::JsonArray root_arr;
        root_arr.push_back(base::Json(base::move(inner)));
        root_arr.push_back("discarded-sibling");
        base::Json root(base::move(root_arr));

        *root.try_array() = *(*root.try_array())[0].try_array();
        ASSERT_EQ(root.size(), 2u);
        EXPECT_EQ(root[0].try_i64(), base::Optional<base::i64>(1));
        EXPECT_EQ(root[1].try_str(), base::Optional<base::StrView>("nested-copy-heap-string-exceeding-23-byte-sso"));
    }
    {
        base::JsonArray inner;
        inner.push_back(1);
        inner.push_back("nested-move-heap-string-exceeding-23-byte-sso");
        base::JsonArray root_arr;
        root_arr.push_back(base::Json(base::move(inner)));
        root_arr.push_back("discarded-sibling");
        base::Json root(base::move(root_arr));

        *root.try_array() = base::move(*(*root.try_array())[0].try_array());
        ASSERT_EQ(root.size(), 2u);
        EXPECT_EQ(root[0].try_i64(), base::Optional<base::i64>(1));
        EXPECT_EQ(root[1].try_str(), base::Optional<base::StrView>("nested-move-heap-string-exceeding-23-byte-sso"));
    }

    // JsonObject child-to-parent copy/move assignment via try_object() and aliased key insertion.
    {
        base::JsonObject child;
        child["k"] = "nested-val-long-enough-for-heap-allocation";
        base::JsonObject root_obj;
        root_obj["child"] = base::Json(base::move(child));
        root_obj["other"] = 123;
        base::Json root(base::move(root_obj));
        *root.try_object() = *root.find("child")->try_object();
        EXPECT_EQ(root.size(), 1u);
        EXPECT_EQ(root["k"].try_str(), base::Optional<base::StrView>("nested-val-long-enough-for-heap-allocation"));
    }
    {
        base::JsonObject child;
        child["k"] = "nested-move-obj-long-enough-for-heap-alloc";
        base::JsonObject root_obj;
        root_obj["child"] = base::Json(base::move(child));
        root_obj["other"] = 123;
        base::Json root(base::move(root_obj));
        *root.try_object() = base::move(*root.find("child")->try_object());
        EXPECT_EQ(root.size(), 1u);
        EXPECT_EQ(root["k"].try_str(), base::Optional<base::StrView>("nested-move-obj-long-enough-for-heap-alloc"));
    }
    {
        base::JsonObject obj2;
        obj2["long_key_exceeding_sso_buffer_size"] = "target_key_exceeding_sso_buffer_size";
        obj2[obj2["long_key_exceeding_sso_buffer_size"].str_or()] = 77;
        EXPECT_EQ(obj2["target_key_exceeding_sso_buffer_size"].try_i64(), base::Optional<base::i64>(77));
    }
}

TEST(JsonDomTest, InsertionOrderedVsSortedAndDuplicateKeyLastWins) {
    // Insertion-ordered object preserves insertion order.
    base::JsonObject ordered_obj;
    ordered_obj["z"] = 1;
    ordered_obj["a"] = 2;
    ordered_obj["m"] = 3;
    ordered_obj["a"] = 20; // updates in-place keeping position
    base::Json ordered(base::move(ordered_obj));
    ASSERT_EQ(ordered.size(), 3u);
    EXPECT_EQ(base::dump_json(ordered), R"({"z":1,"a":20,"m":3})");

    // Sorted object maintains sorted order on operator[], insert_or_assign, set, find, erase.
    base::JsonObject sorted_obj = base::JsonObject::sorted();
    sorted_obj["z"] = 1;
    sorted_obj["a"] = 2;
    sorted_obj["m"] = 3;
    sorted_obj.insert_or_assign("b", 4);
    sorted_obj.set("m", 30);
    base::Json sorted(base::move(sorted_obj));
    EXPECT_TRUE(sorted.is_sorted_object());
    EXPECT_EQ(base::dump_json(sorted), R"({"a":2,"b":4,"m":30,"z":1})");
    ASSERT_NE(sorted.try_object(), nullptr);
    EXPECT_EQ(sorted.try_object()->find("b")->second.try_i64(), base::Optional<base::i64>(4));
    EXPECT_EQ(sorted.try_object()->find("missing"), sorted.try_object()->end());
    EXPECT_TRUE(sorted.try_object()->erase("b"));
    EXPECT_FALSE(sorted.try_object()->erase("b"));
    EXPECT_EQ(base::dump_json(sorted), R"({"a":2,"m":30,"z":1})");

    // Calling sort_keys() on an insertion-ordered object updates is_sorted_object().
    ordered.try_object()->push_back("a", 99); // manual duplicate
    ordered.try_object()->sort_keys();
    EXPECT_TRUE(ordered.is_sorted_object());
    EXPECT_EQ(base::dump_json(ordered), R"({"a":99,"m":3,"z":1})");

    // Duplicate-key last-wins in parse_json (both unsorted and sorted modes).
    const base::StrView dup = R"({"b":1,"a":2,"b":3,"c":4,"a":5})";
    auto p_unsorted = base::parse_json(dup);
    ASSERT_TRUE(p_unsorted.has_value());
    EXPECT_FALSE(p_unsorted->is_sorted_object());
    EXPECT_EQ(p_unsorted->size(), 3u);
    EXPECT_EQ((*p_unsorted)["b"].try_i64(), base::Optional<base::i64>(3));
    EXPECT_EQ((*p_unsorted)["a"].try_i64(), base::Optional<base::i64>(5));
    EXPECT_EQ((*p_unsorted)["c"].try_i64(), base::Optional<base::i64>(4));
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
    EXPECT_EQ(huge->try_f64(), base::Optional<base::f64>(1e20));
}

TEST(JsonDomTest, DuplicateKeyObjectEqualityIsSymmetric) {
    // Small (size <= 32) duplicate-key objects: ("x",1),("x",1) vs ("x",1),("x",2) must be false in both directions.
    {
        base::JsonObject oa;
        oa.push_back("x", 1);
        oa.push_back("x", 1);
        base::Json a(base::move(oa));

        base::JsonObject ob;
        ob.push_back("x", 1);
        ob.push_back("x", 2);
        base::Json b(base::move(ob));

        EXPECT_FALSE(a == b);
        EXPECT_FALSE(b == a);
        EXPECT_FALSE(base::json_equal(a, b, false));
        EXPECT_FALSE(base::json_equal(b, a, false));

        base::JsonObject oc;
        oc.push_back("x", 2);
        oc.push_back("x", 1);
        base::Json c(base::move(oc));
        EXPECT_TRUE(b == c);
        EXPECT_TRUE(c == b);
        EXPECT_FALSE(base::json_equal(b, c, true));
        EXPECT_FALSE(base::json_equal(c, b, true));

        base::JsonObject od;
        od.push_back("x", 1.0);
        od.push_back("x", 1u);
        base::Json d(base::move(od));
        EXPECT_TRUE(a == d);
        EXPECT_TRUE(d == a);

        base::JsonObject oe;
        oe.push_back("x", 1);
        oe.push_back("y", 1);
        base::Json e(base::move(oe));
        EXPECT_FALSE(a == e);
        EXPECT_FALSE(e == a);
    }

    // Large (size > 32) duplicate-key objects exercising hash-table duplicate detection + matched-index fallback.
    {
        constexpr int kUnique = 38;
        base::JsonObject oa;
        base::JsonObject ob;
        base::JsonObject oc;
        base::JsonObject o_unique;
        for (int i = 0; i < kUnique; ++i) {
            oa.push_back(base::format("k{:02d}", i), i);
            o_unique.push_back(base::format("k{:02d}", i), i);
        }
        oa.push_back("x", 1);
        oa.push_back("x", 1);

        for (int i = kUnique - 1; i >= 0; --i) {
            ob.push_back(base::format("k{:02d}", i), i);
            oc.push_back(base::format("k{:02d}", i), i);
        }
        ob.push_back("x", 1);
        ob.push_back("x", 2);
        oc.push_back("x", 2);
        oc.push_back("x", 1);

        o_unique.push_back("x", 1);
        o_unique.push_back("y", 1);

        base::Json big_a(base::move(oa));
        base::Json big_b(base::move(ob));
        base::Json big_c(base::move(oc));
        base::Json big_unique(base::move(o_unique));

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
        base::JsonArray arr;
        arr.push_back(i * 2);
        arr.push_back(static_cast<base::u64>(i) + 1000u);
        base::JsonObject item;
        item["id"] = i;
        item["label"] = base::format("item-number-{:02d}-with-heap-backing-string", i);
        item["arr"] = base::Json(base::move(arr));
        svec.push_back(base::Json(base::move(item)));
    }
    svec.erase(svec.begin() + 5, svec.begin() + 10);
    ASSERT_EQ(svec.size(), 19u);
    EXPECT_EQ(svec[4]["id"].try_i64(), base::Optional<base::i64>(4));
    EXPECT_EQ(svec[5]["id"].try_i64(), base::Optional<base::i64>(10));
    EXPECT_EQ(svec[18]["label"].try_str(), base::Optional<base::StrView>("item-number-23-with-heap-backing-string"));

    // Exercise Json(JsonArray) and Json(JsonObject) ctors (empty zero-alloc + non-empty).
    base::Json empty_from_arr{base::JsonArray{}};
    base::Json empty_from_obj{base::JsonObject::sorted()};
    EXPECT_EQ(empty_from_arr.try_array()->data(), nullptr);
    EXPECT_EQ(empty_from_obj.try_object()->data(), nullptr);
    EXPECT_TRUE(empty_from_obj.is_sorted_object());

    // Namespace-scope base::swap for Json, JsonArray, and JsonObject.
    {
        base::JsonArray a_arr;
        a_arr.push_back(1);
        base::Json a(base::move(a_arr));
        base::JsonObject b_obj = base::JsonObject::sorted();
        b_obj.set("k", "val");
        base::Json b(base::move(b_obj));
        base::swap(a, b);
        EXPECT_TRUE(a.is_sorted_object() && a["k"].try_str() == base::Optional<base::StrView>("val"));
        EXPECT_TRUE(b.is_array() && b.size() == 1u && b[0].try_i64() == base::Optional<base::i64>(1));

        base::JsonArray arr1;
        arr1.push_back(10);
        base::JsonArray arr2;
        arr2.push_back(20);
        arr2.push_back(30);
        base::swap(arr1, arr2);
        EXPECT_EQ(arr1.size(), 2u);
        EXPECT_EQ(arr2.size(), 1u);
        EXPECT_EQ(arr1[1].try_i64(), base::Optional<base::i64>(30));
        EXPECT_NE(arr1, arr2);

        base::JsonObject obj1 = base::JsonObject::sorted();
        obj1.set("a", 1);
        base::JsonObject obj2 = base::JsonObject::unsorted();
        obj2.set("z", 2);
        base::swap(obj1, obj2);
        EXPECT_FALSE(obj1.is_sorted());
        EXPECT_TRUE(obj2.is_sorted());
        EXPECT_EQ(obj1.find_value("z")->try_i64(), base::Optional<base::i64>(2));
        EXPECT_EQ(obj2.find_value("a")->try_i64(), base::Optional<base::i64>(1));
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
    const auto *entries = sorted->try_object()->data();
    for (base::usize i = 0; i < 26; ++i) {
        EXPECT_EQ(entries[i].first, base::format("k{:02d}", i));
        const base::i64 expected = (i % 5 == 0) ? static_cast<base::i64>(i + 1000) : static_cast<base::i64>(i);
        EXPECT_EQ(entries[i].second.try_i64(), base::Optional<base::i64>(expected));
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
        base::String clean = base::String::repeated('a', len);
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
        base::String base_s = base::String::repeated('x', total);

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
        base::String doc = base::String::repeated(' ', spaces);
        doc.append("42");
        doc.append_repeated(' ', spaces);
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
        const auto *entries = parsed_unsorted->try_object()->data();
        for (int idx = 0; idx < kKeys; ++idx) {
            const int orig = (kKeys - 1) - idx;
            EXPECT_EQ(entries[idx].first, base::format("k{:04d}", orig));
            const base::i64 expected = (orig % 10 == 0) ? static_cast<base::i64>(orig + 100000) : static_cast<base::i64>(orig);
            EXPECT_EQ(entries[idx].second.try_i64(), base::Optional<base::i64>(expected));
        }

        // Same stream parsed with sort_keys = true: strictly ascending with last-wins values.
        auto parsed_sorted = base::parse_json(w.view(), {.sort_keys = true});
        ASSERT_TRUE(parsed_sorted.has_value());
        EXPECT_TRUE(parsed_sorted->is_sorted_object());
        ASSERT_EQ(parsed_sorted->size(), static_cast<base::usize>(kKeys));
        const auto *sentries = parsed_sorted->try_object()->data();
        for (int i = 0; i < kKeys; ++i) {
            EXPECT_EQ(sentries[i].first, base::format("k{:04d}", i));
            const base::i64 expected = (i % 10 == 0) ? static_cast<base::i64>(i + 100000) : static_cast<base::i64>(i);
            EXPECT_EQ(sentries[i].second.try_i64(), base::Optional<base::i64>(expected));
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
        EXPECT_EQ(obj.find_value("k2500")->try_i64(), base::Optional<base::i64>(2500));
    }

    // 3. Large unsorted json_equal (> 64 keys): equal, value mismatch, key mismatch, and raw duplicate mismatch.
    {
        constexpr int kN = 128;
        base::JsonObject oa;
        base::JsonObject ob;
        oa.reserve(kN);
        ob.reserve(kN);
        for (int i = 0; i < kN; ++i) {
            oa.push_back(base::format("field_{:03d}", i), i * 3);
        }
        for (int i = kN - 1; i >= 0; --i) {
            ob.push_back(base::format("field_{:03d}", i), i * 3);
        }
        base::Json a(base::move(oa));
        base::Json b(base::move(ob));
        EXPECT_TRUE(base::json_equal(a, b, false));
        EXPECT_FALSE(base::json_equal(a, b, true));

        // Value mismatch on one key.
        (*b.try_object())["field_077"] = -1;
        EXPECT_FALSE(base::json_equal(a, b, false));
        (*b.try_object())["field_077"] = 77 * 3;
        EXPECT_TRUE(base::json_equal(a, b, false));

        // Key mismatch (same size).
        ASSERT_TRUE(b.try_object()->erase("field_000"));
        (*b.try_object())["field_999"] = 0;
        EXPECT_FALSE(base::json_equal(a, b, false));

        // Duplicate key in LHS vs distinct keys in RHS of equal size must NOT compare equal.
        base::JsonObject o_dup;
        o_dup.reserve(kN);
        o_dup.push_back("field_001", 3);
        for (int i = 1; i < kN; ++i) {
            o_dup.push_back(base::format("field_{:03d}", i), i * 3);
        }
        base::Json dup_lhs(base::move(o_dup));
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
        EXPECT_EQ(p_min->try_i64(), base::Optional<base::i64>(std::numeric_limits<base::i64>::min()));

        auto p_max = base::parse_json("9223372036854775807");
        ASSERT_TRUE(p_max.has_value());
        EXPECT_TRUE(p_max->is_int());
        EXPECT_EQ(p_max->try_i64(), base::Optional<base::i64>(std::numeric_limits<base::i64>::max()));

        auto p_i64_over = base::parse_json("9223372036854775808");
        ASSERT_TRUE(p_i64_over.has_value());
        EXPECT_TRUE(p_i64_over->is_uint());
        EXPECT_EQ(p_i64_over->try_u64(), base::Optional<base::u64>(9223372036854775808ULL));

        auto p_u64_max = base::parse_json("18446744073709551615");
        ASSERT_TRUE(p_u64_max.has_value());
        EXPECT_TRUE(p_u64_max->is_uint());
        EXPECT_EQ(p_u64_max->try_u64(), base::Optional<base::u64>(std::numeric_limits<base::u64>::max()));

        auto p_u64_over = base::parse_json("18446744073709551616");
        ASSERT_TRUE(p_u64_over.has_value());
        EXPECT_TRUE(p_u64_over->is_double());
        EXPECT_EQ(p_u64_over->try_f64(), base::Optional<base::f64>(18446744073709551616.0));

        auto p_i64_under = base::parse_json("-9223372036854775809");
        ASSERT_TRUE(p_i64_under.has_value());
        EXPECT_TRUE(p_i64_under->is_double());
        EXPECT_EQ(p_i64_under->try_f64(), base::Optional<base::f64>(-9223372036854775808.0));

        auto p_neg_zero = base::parse_json("-0");
        ASSERT_TRUE(p_neg_zero.has_value());
        EXPECT_TRUE(p_neg_zero->is_int());
        EXPECT_EQ(p_neg_zero->try_i64(), base::Optional<base::i64>(0));

        auto p_neg_zero_f = base::parse_json("-0.0");
        ASSERT_TRUE(p_neg_zero_f.has_value());
        EXPECT_TRUE(p_neg_zero_f->is_double());
        ASSERT_TRUE(p_neg_zero_f->try_f64().has_value());
        EXPECT_EQ(*p_neg_zero_f->try_f64(), 0.0);
        EXPECT_TRUE(std::signbit(*p_neg_zero_f->try_f64()));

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

// --- v0.5.0 Total JsonRef, try_int<T>, visit, JsonDecodeError, and Table-Driven Runtime ---

TEST(JsonDomTest, TotalJsonRefChainingAndMissingVsNull) {
    auto parsed = base::parse_json(R"({
        "explicit_null": null,
        "flag": true,
        "count": 7,
        "nested": {
            "items": [
                {"name": "first", "vals": [10, 20]},
                {"name": "second"}
            ]
        }
    })");
    ASSERT_TRUE(parsed.has_value());
    const base::Json &root = *parsed;

    // Missing vs explicit null distinction.
    const base::JsonRef missing = root["does_not_exist"];
    const base::JsonRef nul = root["explicit_null"];
    EXPECT_TRUE(missing.is_missing());
    EXPECT_FALSE(missing.exists());
    EXPECT_FALSE(static_cast<bool>(missing));
    EXPECT_EQ(missing.ptr(), nullptr);
    EXPECT_EQ(missing.kind(), base::JsonKind::Null);
    EXPECT_FALSE(missing.is_null());
    EXPECT_FALSE(missing.is_bool());
    EXPECT_FALSE(missing.is_int());
    EXPECT_FALSE(missing.is_uint());
    EXPECT_FALSE(missing.is_double());
    EXPECT_FALSE(missing.is_number());
    EXPECT_FALSE(missing.is_string());
    EXPECT_FALSE(missing.is_array());
    EXPECT_FALSE(missing.is_object());
    EXPECT_FALSE(missing.is_sorted_object());
    EXPECT_EQ(missing.size(), 0u);
    EXPECT_TRUE(missing.empty());
    EXPECT_TRUE(missing.elements().empty());
    EXPECT_TRUE(missing.members().empty());
    EXPECT_EQ(missing.find("x"), nullptr);
    EXPECT_FALSE(missing.contains("x"));
    EXPECT_FALSE(missing.try_bool().has_value());
    EXPECT_FALSE(missing.try_i64().has_value());
    EXPECT_FALSE(missing.try_u64().has_value());
    EXPECT_FALSE(missing.try_f64().has_value());
    EXPECT_FALSE(missing.try_int<int>().has_value());
    EXPECT_FALSE(missing.try_str().has_value());
    EXPECT_EQ(missing.try_string(), nullptr);
    EXPECT_EQ(missing.try_array(), nullptr);
    EXPECT_EQ(missing.try_object(), nullptr);
    EXPECT_TRUE(missing.bool_or(true));
    EXPECT_EQ(missing.i64_or(-3), -3);
    EXPECT_EQ(missing.u64_or(9u), 9u);
    EXPECT_EQ(missing.f64_or(1.25), 1.25);
    EXPECT_EQ(missing.str_or("def"), "def");

    EXPECT_FALSE(nul.is_missing());
    EXPECT_TRUE(nul.exists());
    EXPECT_TRUE(static_cast<bool>(nul));
    EXPECT_NE(nul.ptr(), nullptr);
    EXPECT_TRUE(nul.is_null());
    EXPECT_EQ(nul.kind(), base::JsonKind::Null);

    // Total chaining through valid, missing, OOB, and wrong-kind intermediates.
    EXPECT_EQ(root["nested"]["items"][0]["vals"][1].try_i64(), base::Optional<base::i64>(20));
    EXPECT_EQ(root["nested"]["items"][0]["name"].str_or(), "first");
    EXPECT_TRUE(root["nested"]["items"][99]["name"].is_missing());
    EXPECT_TRUE(root["nested"]["items"][1]["vals"][0].is_missing());
    EXPECT_TRUE(root["count"]["not_an_object"][0].is_missing());
    EXPECT_TRUE(root["flag"][0]["deep"].is_missing());
    EXPECT_EQ(root["nested"]["missing"][0]["x"].i64_or(-1), -1);

    // elements() and members() on both Json and JsonRef.
    EXPECT_EQ(root.members().size(), 4u);
    EXPECT_EQ(root.ref().members().size(), 4u);
    EXPECT_TRUE(root.elements().empty());
    EXPECT_EQ(root["nested"]["items"].elements().size(), 2u);
    EXPECT_TRUE(root["nested"]["items"].members().empty());
    EXPECT_EQ(root["nested"]["items"][0]["vals"].elements().size(), 2u);
    EXPECT_EQ(root["nested"]["items"][0]["vals"].elements()[0].try_i64(), base::Optional<base::i64>(10));

    // JsonRef constructed from nullptr / pointer.
    const base::JsonRef from_null(nullptr);
    EXPECT_TRUE(from_null.is_missing());
    const base::JsonRef from_ptr(root.find("count"));
    EXPECT_TRUE(from_ptr.exists());
    EXPECT_EQ(from_ptr.try_int<int>(), base::Optional<int>(7));
}

TEST(JsonDomTest, StrictTryIntBoundsAndDoubleRejection) {
    // Signed 8-bit bounds: [-128, 127].
    EXPECT_EQ(base::Json(-128).try_int<base::i8>(), base::Optional<base::i8>(-128));
    EXPECT_EQ(base::Json(127).try_int<base::i8>(), base::Optional<base::i8>(127));
    EXPECT_FALSE(base::Json(-129).try_int<base::i8>().has_value());
    EXPECT_FALSE(base::Json(128).try_int<base::i8>().has_value());
    EXPECT_EQ(base::Json(127u).try_int<base::i8>(), base::Optional<base::i8>(127));
    EXPECT_FALSE(base::Json(128u).try_int<base::i8>().has_value());

    // Unsigned 8-bit bounds: [0, 255].
    EXPECT_EQ(base::Json(0).try_int<base::u8>(), base::Optional<base::u8>(0u));
    EXPECT_EQ(base::Json(255).try_int<base::u8>(), base::Optional<base::u8>(255u));
    EXPECT_FALSE(base::Json(-1).try_int<base::u8>().has_value());
    EXPECT_FALSE(base::Json(256).try_int<base::u8>().has_value());
    EXPECT_EQ(base::Json(255u).try_int<base::u8>(), base::Optional<base::u8>(255u));
    EXPECT_FALSE(base::Json(256u).try_int<base::u8>().has_value());

    // 16-bit, 32-bit, and 64-bit bounds (including cross-kind Int <-> Uint).
    EXPECT_EQ(base::Json(std::numeric_limits<base::i16>::min()).try_int<base::i16>(),
              base::Optional<base::i16>(std::numeric_limits<base::i16>::min()));
    EXPECT_FALSE(base::Json(static_cast<base::i64>(std::numeric_limits<base::i16>::max()) + 1).try_int<base::i16>().has_value());
    EXPECT_EQ(base::Json(std::numeric_limits<base::u32>::max()).try_int<base::u32>(),
              base::Optional<base::u32>(std::numeric_limits<base::u32>::max()));
    EXPECT_FALSE(base::Json(static_cast<base::u64>(std::numeric_limits<base::u32>::max()) + 1).try_int<base::u32>().has_value());
    EXPECT_EQ(base::Json(std::numeric_limits<base::i64>::min()).try_int<base::i64>(),
              base::Optional<base::i64>(std::numeric_limits<base::i64>::min()));
    EXPECT_EQ(base::Json(std::numeric_limits<base::i64>::max()).try_int<base::i64>(),
              base::Optional<base::i64>(std::numeric_limits<base::i64>::max()));
    EXPECT_FALSE(base::Json(std::numeric_limits<base::u64>::max()).try_int<base::i64>().has_value());
    EXPECT_EQ(base::Json(std::numeric_limits<base::u64>::max()).try_int<base::u64>(),
              base::Optional<base::u64>(std::numeric_limits<base::u64>::max()));
    EXPECT_FALSE(base::Json(-1).try_int<base::u64>().has_value());

    // Strict Double rejection: even integral doubles like 0.0 and 42.0 are rejected by try_int<T>().
    for (double d : {0.0, -0.0, 1.0, 42.0, 1.5, -1.5, 1e300, std::numeric_limits<double>::quiet_NaN()}) {
        const base::Json jd(d);
        EXPECT_FALSE(jd.try_int<int>().has_value()) << d;
        EXPECT_FALSE(jd.try_int<base::i64>().has_value()) << d;
        EXPECT_FALSE(jd.try_int<base::u64>().has_value()) << d;
        EXPECT_FALSE(jd.ref().try_int<int>().has_value()) << d;
    }

    // Non-numeric kinds rejected.
    EXPECT_FALSE(base::Json(nullptr).try_int<int>().has_value());
    EXPECT_FALSE(base::Json(true).try_int<int>().has_value());
    EXPECT_FALSE(base::Json("42").try_int<int>().has_value());
    EXPECT_FALSE(base::Json::array().try_int<int>().has_value());
    EXPECT_FALSE(base::Json::object().try_int<int>().has_value());
}

TEST(JsonDomTest, VisitConstMutableAndJsonRef) {
    auto tag_of = [](const auto &node) -> base::StrView {
        return node.visit([](const auto &v) -> base::StrView {
            using T = base::remove_cvref_t<decltype(v)>;
            if constexpr (base::SameAs<T, base::nullptr_t>)
                return "null";
            else if constexpr (base::SameAs<T, bool>)
                return v ? "true" : "false";
            else if constexpr (base::SameAs<T, base::i64>)
                return "i64";
            else if constexpr (base::SameAs<T, base::u64>)
                return "u64";
            else if constexpr (base::SameAs<T, base::f64>)
                return "f64";
            else if constexpr (base::SameAs<T, base::String>)
                return "string";
            else if constexpr (base::SameAs<T, base::JsonArray>)
                return "array";
            else if constexpr (base::SameAs<T, base::JsonObject>)
                return "object";
            else
                return "unexpected";
        });
    };

    const base::Json j_null;
    const base::Json j_true(true);
    const base::Json j_i(-5);
    const base::Json j_u(5u);
    const base::Json j_d(2.5);
    const base::Json j_s("hi");
    const base::Json j_a = base::Json::array();
    const base::Json j_o = base::Json::object();

    EXPECT_EQ(tag_of(j_null), "null");
    EXPECT_EQ(tag_of(j_true), "true");
    EXPECT_EQ(tag_of(j_i), "i64");
    EXPECT_EQ(tag_of(j_u), "u64");
    EXPECT_EQ(tag_of(j_d), "f64");
    EXPECT_EQ(tag_of(j_s), "string");
    EXPECT_EQ(tag_of(j_a), "array");
    EXPECT_EQ(tag_of(j_o), "object");

    // JsonRef dispatches nullptr_t for both missing and Null.
    EXPECT_EQ(tag_of(base::JsonRef{}), "null");
    EXPECT_EQ(tag_of(j_null.ref()), "null");
    EXPECT_EQ(tag_of(j_s.ref()), "string");
    EXPECT_EQ(tag_of(j_o.ref()), "object");

    // Mutable visit allows in-place mutation.
    base::Json mut_i(10);
    mut_i.visit([](auto &v) {
        if constexpr (base::SameAs<base::remove_cvref_t<decltype(v)>, base::i64>) v += 5;
    });
    EXPECT_EQ(mut_i.try_i64(), base::Optional<base::i64>(15));

    base::Json mut_arr = base::Json::array();
    mut_arr.visit([](auto &v) {
        if constexpr (base::SameAs<base::remove_cvref_t<decltype(v)>, base::JsonArray>) v.push_back("added");
    });
    EXPECT_EQ(mut_arr.size(), 1u);
    EXPECT_EQ(mut_arr[0].try_str(), base::Optional<base::StrView>("added"));
}

TEST(JsonReaderTest, AccessorsAndKeyOffsetTracking) {
    const base::StrView doc = "\xEF\xBB\xBF{\n  \"alpha\": 1,\n  \"\": 2,\n  \"b\\nc\": 3\n}";
    base::JsonReadOptions opts;
    opts.max_depth = 32;
    base::JsonReader r(doc, opts);
    EXPECT_EQ(r.input(), doc);
    EXPECT_EQ(r.options().max_depth, 32u);

    ASSERT_TRUE(r.begin_object());
    bool first = true;
    base::String key;
    base::usize key_start = 0;

    ASSERT_TRUE(r.next_object_key_with_offset(first, key, key_start));
    EXPECT_EQ(key, "alpha");
    EXPECT_EQ(doc[key_start], 'a');
    EXPECT_EQ(doc[key_start - 1], '"');
    int v = 0;
    ASSERT_TRUE(r.read_int(v));
    EXPECT_EQ(v, 1);

    ASSERT_TRUE(r.next_object_key_with_offset(first, key, key_start));
    EXPECT_EQ(key, "");
    EXPECT_EQ(doc[key_start], '"');
    EXPECT_EQ(doc[key_start - 1], '"');
    ASSERT_TRUE(r.read_int(v));
    EXPECT_EQ(v, 2);

    ASSERT_TRUE(r.next_object_key_with_offset(first, key, key_start));
    EXPECT_EQ(key, "b\nc");
    EXPECT_EQ(doc[key_start], 'b');
    EXPECT_EQ(doc[key_start - 1], '"');
    ASSERT_TRUE(r.read_int(v));
    EXPECT_EQ(v, 3);

    EXPECT_FALSE(r.next_object_key_with_offset(first, key, key_start));
    EXPECT_FALSE(r.has_error());
    EXPECT_TRUE(r.expect_eof());
}

TEST(JsonErrorTest, DecodeErrorPathPrependingAndFormatting) {
    EXPECT_EQ(base::json_error_code_name(base::JsonErrorCode::DuplicateKey), "DuplicateKey");

    base::JsonDecodeError err;
    EXPECT_FALSE(static_cast<bool>(err));
    err.code = base::JsonErrorCode::NumberOutOfRange;
    err.offset = 24;
    err.detail = "integer out of range";
    EXPECT_TRUE(static_cast<bool>(err));

    err.prepend_field("volume_db");
    EXPECT_EQ(err.path, "volume_db");
    err.prepend_index(1);
    EXPECT_EQ(err.path, "[1].volume_db");
    err.prepend_index(0);
    EXPECT_EQ(err.path, "[0][1].volume_db");
    err.prepend_field("tracks");
    EXPECT_EQ(err.path, "tracks[0][1].volume_db");
    err.prepend_field("options");
    EXPECT_EQ(err.path, "options.tracks[0][1].volume_db");

    // Empty path -> prepend_index.
    base::JsonDecodeError idx_err;
    idx_err.prepend_index(3);
    EXPECT_EQ(idx_err.path, "[3]");
    idx_err.prepend_field("arr");
    EXPECT_EQ(idx_err.path, "arr[3]");

    // Formatting without source input (DOM decode error).
    const base::String dom_fmt = base::format_json_error(err);
    EXPECT_EQ(dom_fmt, "NumberOutOfRange at options.tracks[0][1].volume_db: integer out of range");

    // Formatting with source input (text decode error with line:col and caret).
    const base::StrView src = "{\"options\":{\"tracks\":[[{\"volume_db\":999999}]]}}";
    err.offset = 36;
    const base::String text_fmt = base::format_json_error(err, src);
    EXPECT_TRUE(text_fmt.starts_with("1:37: NumberOutOfRange at options.tracks[0][1].volume_db: integer out of range\n"));
    EXPECT_TRUE(text_fmt.ends_with("^"));
}

TEST(JsonTableRuntimeTest, DecodeEncodeObjectTextAndDom) {
    struct SampleObj {
        int id = 0;
        base::String label{"default_label"};
        base::Optional<int> opt{};
        int nullable_state = 0; // 0 = absent, 1 = null, 2 = value
        int nullable_val = 0;
        int skipped = 999;
    };

    auto read_id_text = [](base::JsonReader &r, void *p, base::JsonDecodeError &) -> bool {
        return r.read_int(static_cast<SampleObj *>(p)->id);
    };
    auto read_id_dom = [](base::JsonRef ref, void *p, base::JsonDecodeError &err) -> bool {
        if (auto v = ref.try_int<int>()) {
            static_cast<SampleObj *>(p)->id = *v;
            return true;
        }
        err.code = base::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        return false;
    };
    auto write_id = [](base::JsonWriter &w, const void *p) { w.write_int(static_cast<const SampleObj *>(p)->id); };

    auto read_label_text = [](base::JsonReader &r, void *p, base::JsonDecodeError &) -> bool {
        return r.read_string(static_cast<SampleObj *>(p)->label);
    };
    auto read_label_dom = [](base::JsonRef ref, void *p, base::JsonDecodeError &err) -> bool {
        if (auto v = ref.try_str()) {
            static_cast<SampleObj *>(p)->label.assign(*v);
            return true;
        }
        err.code = base::JsonErrorCode::ExpectedString;
        err.detail = "expected string";
        return false;
    };
    auto write_label = [](base::JsonWriter &w, const void *p) { w.write_string(static_cast<const SampleObj *>(p)->label.view()); };

    auto read_opt_text = [](base::JsonReader &r, void *p, base::JsonDecodeError &) -> bool {
        auto &opt = static_cast<SampleObj *>(p)->opt;
        if (r.peek() == base::JsonToken::Null) {
            opt.reset();
            return r.read_null();
        }
        int v = 0;
        if (!r.read_int(v)) return false;
        opt = v;
        return true;
    };
    auto read_opt_dom = [](base::JsonRef ref, void *p, base::JsonDecodeError &err) -> bool {
        auto &opt = static_cast<SampleObj *>(p)->opt;
        if (ref.is_null()) {
            opt.reset();
            return true;
        }
        if (auto v = ref.try_int<int>()) {
            opt = *v;
            return true;
        }
        err.code = base::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        return false;
    };
    auto write_opt = [](base::JsonWriter &w, const void *p) { w.write_int(*static_cast<const SampleObj *>(p)->opt); };
    auto is_opt_present = [](const void *p) -> bool { return static_cast<const SampleObj *>(p)->opt.has_value(); };

    auto read_nullable_text = [](base::JsonReader &r, void *p, base::JsonDecodeError &) -> bool {
        auto *o = static_cast<SampleObj *>(p);
        if (r.peek() == base::JsonToken::Null) {
            o->nullable_state = 1;
            return r.read_null();
        }
        if (!r.read_int(o->nullable_val)) return false;
        o->nullable_state = 2;
        return true;
    };
    auto read_nullable_dom = [](base::JsonRef ref, void *p, base::JsonDecodeError &err) -> bool {
        auto *o = static_cast<SampleObj *>(p);
        if (ref.is_null()) {
            o->nullable_state = 1;
            return true;
        }
        if (auto v = ref.try_int<int>()) {
            o->nullable_state = 2;
            o->nullable_val = *v;
            return true;
        }
        err.code = base::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        return false;
    };
    auto write_nullable = [](base::JsonWriter &w, const void *p) {
        const auto *o = static_cast<const SampleObj *>(p);
        if (o->nullable_state == 1)
            w.write_null();
        else
            w.write_int(o->nullable_val);
    };
    auto is_nullable_present = [](const void *p) -> bool { return static_cast<const SampleObj *>(p)->nullable_state != 0; };

    const base::detail::JsonFieldDesc fields[] = {
        {.name = "type", .flags = base::detail::kFieldConstTag | base::detail::kFieldRequired, .const_value = "sample"},
        {.name = "id", .flags = base::detail::kFieldRequired, .read_text = read_id_text, .read_dom = read_id_dom, .write = write_id},
        {.name = "label",
         .flags = base::detail::kFieldDefaultable,
         .read_text = read_label_text,
         .read_dom = read_label_dom,
         .write = write_label},
        {.name = "opt",
         .flags = base::detail::kFieldOptional,
         .read_text = read_opt_text,
         .read_dom = read_opt_dom,
         .write = write_opt,
         .is_present = is_opt_present},
        {.name = "nullable",
         .flags = base::detail::kFieldNullable | base::detail::kFieldEmitNull,
         .read_text = read_nullable_text,
         .read_dom = read_nullable_dom,
         .write = write_nullable,
         .is_present = is_nullable_present},
        {.name = "skipped", .flags = base::detail::kFieldSkip},
    };
    const base::StrView ignored[] = {"_c"};
    base::detail::JsonObjectDesc desc{};
    desc.fields = fields;
    desc.ignored_keys = ignored;
    desc.validate = [](const void *p, base::JsonDecodeError &err) -> bool {
        if (static_cast<const SampleObj *>(p)->id < 0) {
            err.code = base::JsonErrorCode::ConstraintViolated;
            err.detail = "id must be non-negative";
            return false;
        }
        return true;
    };

    // In-order & out-of-order + ignored key + defaultable + absent nullable + text/DOM parity.
    {
        const base::StrView src = R"({"_c":"comment","id":42,"type":"sample","opt":null})";
        SampleObj t_obj{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        ASSERT_TRUE(base::detail::decode_object_text(r, desc, &t_obj, err));
        EXPECT_TRUE(r.expect_eof());
        EXPECT_EQ(t_obj.id, 42);
        EXPECT_EQ(t_obj.label, "default_label");
        EXPECT_FALSE(t_obj.opt.has_value());
        EXPECT_EQ(t_obj.nullable_state, 0);

        auto dom = base::parse_json(src);
        ASSERT_TRUE(dom.has_value());
        SampleObj d_obj{};
        base::JsonDecodeError d_err;
        ASSERT_TRUE(base::detail::decode_object_dom(dom->ref(), desc, &d_obj, d_err));
        EXPECT_EQ(d_obj.id, 42);
        EXPECT_EQ(d_obj.label, "default_label");
        EXPECT_FALSE(d_obj.opt.has_value());
        EXPECT_EQ(d_obj.nullable_state, 0);

        // Encode declared order: skips skipped, omits empty opt and absent nullable (even with kFieldEmitNull on nullable!).
        base::JsonWriter w;
        base::detail::encode_object(w, desc, &t_obj);
        EXPECT_EQ(w.view(), R"({"type":"sample","id":42,"label":"default_label"})");

        // Encode sorted order via desc.sort_output + nullable explicit null.
        t_obj.nullable_state = 1;
        desc.sort_output = true;
        base::JsonWriter ws;
        base::detail::encode_object(ws, desc, &t_obj);
        EXPECT_EQ(ws.view(), R"({"id":42,"label":"default_label","nullable":null,"type":"sample"})");
        desc.sort_output = false;

        // Encode sorted order via JsonWriter::options().sort_keys when desc.sort_output == false.
        base::JsonWriter ws_opt({.sort_keys = true});
        EXPECT_TRUE(ws_opt.options().sort_keys);
        base::detail::encode_object(ws_opt, desc, &t_obj);
        EXPECT_EQ(ws_opt.view(), R"({"id":42,"label":"default_label","nullable":null,"type":"sample"})");
    }

    // kFieldOptional | kFieldEmitNull writes null when empty.
    {
        base::detail::JsonFieldDesc emit_fields[6];
        for (base::usize i = 0; i < 6; ++i) emit_fields[i] = fields[i];
        emit_fields[3].flags |= base::detail::kFieldEmitNull;
        base::detail::JsonObjectDesc emit_desc = desc;
        emit_desc.fields = emit_fields;
        SampleObj s{};
        s.id = 5;
        base::JsonWriter w;
        base::detail::encode_object(w, emit_desc, &s);
        EXPECT_EQ(w.view(), R"({"type":"sample","id":5,"label":"default_label","opt":null})");
    }

    // Unknown key (and kFieldSkip key in input) rejected with exact key_start offset.
    {
        const base::StrView src = R"({"type":"sample","id":1,"skipped":2})";
        SampleObj o{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        EXPECT_FALSE(base::detail::decode_object_text(r, desc, &o, err));
        EXPECT_EQ(err.code, base::JsonErrorCode::UnknownKey);
        EXPECT_EQ(err.path, "skipped");
        EXPECT_EQ(src[err.offset], 's');
    }

    // Duplicate key rejected with exact key_start offset; allowed when allow_duplicate = true.
    {
        const base::StrView src = R"({"type":"sample","id":1,"id":2})";
        SampleObj o{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        EXPECT_FALSE(base::detail::decode_object_text(r, desc, &o, err));
        EXPECT_EQ(err.code, base::JsonErrorCode::DuplicateKey);
        EXPECT_EQ(err.path, "id");
        EXPECT_EQ(err.offset, 25u);

        base::detail::JsonObjectDesc dup_ok = desc;
        dup_ok.allow_duplicate = true;
        SampleObj o2{};
        base::JsonReader r2(src);
        base::JsonDecodeError err2;
        ASSERT_TRUE(base::detail::decode_object_text(r2, dup_ok, &o2, err2));
        EXPECT_EQ(o2.id, 2);
    }

    // Missing required key points to obj_start.
    {
        const base::StrView src = R"(   {"type":"sample"})";
        SampleObj o{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        EXPECT_FALSE(base::detail::decode_object_text(r, desc, &o, err));
        EXPECT_EQ(err.code, base::JsonErrorCode::MissingKey);
        EXPECT_EQ(err.path, "id");
        EXPECT_EQ(err.offset, 3u);
    }

    // Const tag mismatch.
    {
        const base::StrView src = R"({"type":"wrong","id":1})";
        SampleObj o{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        EXPECT_FALSE(base::detail::decode_object_text(r, desc, &o, err));
        EXPECT_EQ(err.code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(err.path, "type");
        EXPECT_EQ(src[err.offset], '"');
    }

    // Cross-field validate failure sets offset to obj_start when validate left it 0.
    {
        const base::StrView src = R"(  {"type":"sample","id":-5})";
        SampleObj o{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        EXPECT_FALSE(base::detail::decode_object_text(r, desc, &o, err));
        EXPECT_EQ(err.code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(err.offset, 2u);
        EXPECT_EQ(err.detail, "id must be non-negative");
    }

    // > 64 fields exercises heap/SmallVec bitset fallback.
    {
        constexpr base::usize kWide = 70;
        base::Vec<base::String> names;
        base::Vec<base::detail::JsonFieldDesc> wide_fields;
        names.reserve(kWide);
        wide_fields.reserve(kWide);
        int seen_sum = 0;
        for (base::usize i = 0; i < kWide; ++i) {
            names.push_back(base::format("f{:02d}", static_cast<int>(i)));
        }
        auto read_any_int = [](base::JsonReader &r, void *p, base::JsonDecodeError &) -> bool {
            int v = 0;
            if (!r.read_int(v)) return false;
            *static_cast<int *>(p) += v;
            return true;
        };
        auto read_any_int_dom = [](base::JsonRef ref, void *p, base::JsonDecodeError &err) -> bool {
            if (auto v = ref.try_int<int>()) {
                *static_cast<int *>(p) += *v;
                return true;
            }
            err.code = base::JsonErrorCode::ExpectedInt;
            return false;
        };
        for (base::usize i = 0; i < kWide; ++i) {
            wide_fields.push_back(
                {.name = names[i].view(), .flags = base::detail::kFieldRequired, .read_text = read_any_int, .read_dom = read_any_int_dom});
        }
        base::detail::JsonObjectDesc wide_desc{};
        wide_desc.fields = base::Span<const base::detail::JsonFieldDesc>(wide_fields.data(), wide_fields.size());

        base::JsonWriter w;
        w.begin_object();
        for (base::usize i = 0; i < kWide; ++i) {
            w.key(names[i].view());
            w.write_int(1);
        }
        w.end_object();

        base::JsonReader r(w.view());
        base::JsonDecodeError err;
        ASSERT_TRUE(base::detail::decode_object_text(r, wide_desc, &seen_sum, err));
        EXPECT_EQ(seen_sum, static_cast<int>(kWide));

        // Duplicate on field #69 caught by >64 bitset.
        base::JsonWriter w_dup;
        w_dup.begin_object();
        w_dup.key("f69");
        w_dup.write_int(1);
        w_dup.key("f69");
        w_dup.write_int(2);
        w_dup.end_object();
        base::JsonReader r_dup(w_dup.view());
        base::JsonDecodeError dup_err;
        EXPECT_FALSE(base::detail::decode_object_text(r_dup, wide_desc, &seen_sum, dup_err));
        EXPECT_EQ(dup_err.code, base::JsonErrorCode::DuplicateKey);
        EXPECT_EQ(dup_err.path, "f69");
    }
}

TEST(JsonTableRuntimeTest, DecodeTaggedTextAndDom) {
    struct TaggedResult {
        base::usize alt = 99;
        int val = 0;
    };

    const base::StrView tags[] = {"note", "rest", ""};
    auto decode_alt_text = [](base::usize idx, base::JsonReader &sub, void *p, base::JsonDecodeError &err) -> bool {
        auto *res = static_cast<TaggedResult *>(p);
        res->alt = idx;
        auto read_v = [](base::JsonReader &r, void *q, base::JsonDecodeError &) -> bool {
            return r.read_int(static_cast<TaggedResult *>(q)->val);
        };
        const base::detail::JsonFieldDesc f_note[] = {
            {.name = "type", .flags = base::detail::kFieldConstTag | base::detail::kFieldRequired, .const_value = "note"},
            {.name = "pitch", .flags = base::detail::kFieldRequired, .read_text = read_v},
        };
        const base::detail::JsonFieldDesc f_rest[] = {
            {.name = "type", .flags = base::detail::kFieldConstTag | base::detail::kFieldRequired, .const_value = "rest"},
            {.name = "dur", .flags = base::detail::kFieldRequired, .read_text = read_v},
        };
        const base::detail::JsonFieldDesc f_untagged[] = {
            {.name = "val", .flags = base::detail::kFieldRequired, .read_text = read_v},
        };
        base::detail::JsonObjectDesc d{};
        if (idx == 0)
            d.fields = f_note;
        else if (idx == 1)
            d.fields = f_rest;
        else {
            d.fields = f_untagged;
            d.allow_unknown = true;
        }
        return base::detail::decode_object_text(sub, d, res, err);
    };
    auto decode_alt_dom = [](base::usize idx, base::JsonRef sub, void *p, base::JsonDecodeError &err) -> bool {
        auto *res = static_cast<TaggedResult *>(p);
        res->alt = idx;
        const base::StrView key = (idx == 0) ? "pitch" : (idx == 1 ? "dur" : "val");
        if (auto v = sub[key].try_int<int>()) {
            res->val = *v;
            return true;
        }
        err.code = base::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        err.prepend_field(key);
        return false;
    };

    // Nested inside array: verify exact match AND inner error offset shifted by obj_start relative to outer input.
    {
        const base::StrView doc = R"([ {"pitch":60,"type":"note"}, {"type":"rest","dur":"bad"} ])";
        base::JsonReader r(doc);
        ASSERT_TRUE(r.begin_array());
        bool first = true;

        ASSERT_TRUE(r.next_array_elem(first));
        TaggedResult r0{};
        base::JsonDecodeError e0;
        ASSERT_TRUE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text, &r0, e0));
        EXPECT_EQ(r0.alt, 0u);
        EXPECT_EQ(r0.val, 60);

        ASSERT_TRUE(r.next_array_elem(first));
        TaggedResult r1{};
        base::JsonDecodeError e1;
        EXPECT_FALSE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text, &r1, e1));
        EXPECT_EQ(e1.code, base::JsonErrorCode::ExpectedInt);
        EXPECT_EQ(e1.path, "dur");
        // Verify err.offset points directly at `"bad"` in outer doc!
        EXPECT_EQ(doc.substr(e1.offset, 5), "\"bad\"");
    }

    // Absent tag and null tag both select default_idx when provided; fail cleanly when no default.
    for (base::StrView src : {R"({"val":77})", R"({"type":null,"val":77})"}) {
        TaggedResult tr{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        ASSERT_TRUE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text, &tr, err));
        EXPECT_EQ(tr.alt, 2u);
        EXPECT_EQ(tr.val, 77);

        auto dom = base::parse_json(src);
        ASSERT_TRUE(dom.has_value());
        TaggedResult dr{};
        base::JsonDecodeError derr;
        ASSERT_TRUE(base::detail::decode_tagged_dom(dom->ref(), "type", tags, base::Optional<base::usize>(2), decode_alt_dom, &dr, derr));
        EXPECT_EQ(dr.alt, 2u);
        EXPECT_EQ(dr.val, 77);

        // Without default_idx: rejected.
        TaggedResult fail_tr{};
        base::JsonReader fr(src);
        base::JsonDecodeError ferr;
        EXPECT_FALSE(base::detail::decode_tagged_text(fr, "type", tags, base::nullopt, decode_alt_text, &fail_tr, ferr));
        EXPECT_EQ(ferr.path, "type");

        TaggedResult fail_dr{};
        base::JsonDecodeError fderr;
        EXPECT_FALSE(base::detail::decode_tagged_dom(dom->ref(), "type", tags, base::nullopt, decode_alt_dom, &fail_dr, fderr));
        EXPECT_EQ(fderr.path, "type");
    }

    // Unknown tag and empty string tag (when "" is placeholder for default_idx) rejected.
    for (base::StrView src : {R"({"type":"mystery"})", R"({"type":""})"}) {
        TaggedResult tr{};
        base::JsonReader r(src);
        base::JsonDecodeError err;
        EXPECT_FALSE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text, &tr, err));
        EXPECT_EQ(err.code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(err.path, "type");

        auto dom = base::parse_json(src);
        ASSERT_TRUE(dom.has_value());
        TaggedResult dr{};
        base::JsonDecodeError derr;
        EXPECT_FALSE(base::detail::decode_tagged_dom(dom->ref(), "type", tags, base::Optional<base::usize>(2), decode_alt_dom, &dr, derr));
        EXPECT_EQ(derr.code, base::JsonErrorCode::ConstraintViolated);
        EXPECT_EQ(derr.path, "type");
    }

    // Duplicate tag key: rejected with DuplicateKey at second key offset when !allow_duplicate; last tag wins when allow_duplicate.
    {
        auto decode_alt_text_dup = [](base::usize idx, base::JsonReader &sub, void *p, base::JsonDecodeError &err) -> bool {
            auto *res = static_cast<TaggedResult *>(p);
            res->alt = idx;
            auto read_v = [](base::JsonReader &r, void *q, base::JsonDecodeError &) -> bool {
                return r.read_int(static_cast<TaggedResult *>(q)->val);
            };
            const base::detail::JsonFieldDesc f_note[] = {
                {.name = "pitch", .flags = base::detail::kFieldRequired, .read_text = read_v},
            };
            const base::detail::JsonFieldDesc f_rest[] = {
                {.name = "dur", .flags = base::detail::kFieldRequired, .read_text = read_v},
            };
            const base::detail::JsonFieldDesc f_untagged[] = {
                {.name = "val", .flags = base::detail::kFieldRequired, .read_text = read_v},
            };
            base::detail::JsonObjectDesc d{};
            d.allow_unknown = true;
            d.allow_duplicate = true;
            if (idx == 0) {
                d.fields = f_note;
            } else if (idx == 1) {
                d.fields = f_rest;
            } else {
                d.fields = f_untagged;
            }
            return base::detail::decode_object_text(sub, d, res, err);
        };

        const base::StrView dup_src = R"(  {"type":"note","dur":8,"type":"rest"})";
        {
            TaggedResult tr{};
            base::JsonReader r(dup_src);
            base::JsonDecodeError err;
            EXPECT_FALSE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text_dup, &tr, err,
                                                          /*allow_duplicate=*/false));
            EXPECT_EQ(err.code, base::JsonErrorCode::DuplicateKey);
            EXPECT_EQ(err.path, "type");
            EXPECT_EQ(dup_src.substr(err.offset, 4), "type");
            EXPECT_GT(err.offset, 20u);
        }
        {
            TaggedResult tr{};
            base::JsonReader r(dup_src);
            base::JsonDecodeError err;
            ASSERT_TRUE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text_dup, &tr, err,
                                                         /*allow_duplicate=*/true));
            EXPECT_EQ(tr.alt, 1u);
            EXPECT_EQ(tr.val, 8);
        }
        // Last-wins transitioning string -> null and null -> string.
        {
            const base::StrView to_null = R"({"type":"note","val":5,"type":null})";
            TaggedResult tr{};
            base::JsonReader r(to_null);
            base::JsonDecodeError err;
            ASSERT_TRUE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text_dup, &tr, err,
                                                         /*allow_duplicate=*/true));
            EXPECT_EQ(tr.alt, 2u);
            EXPECT_EQ(tr.val, 5);
        }
        {
            const base::StrView from_null = R"({"type":null,"pitch":64,"type":"note"})";
            TaggedResult tr{};
            base::JsonReader r(from_null);
            base::JsonDecodeError err;
            ASSERT_TRUE(base::detail::decode_tagged_text(r, "type", tags, base::Optional<base::usize>(2), decode_alt_text_dup, &tr, err,
                                                         /*allow_duplicate=*/true));
            EXPECT_EQ(tr.alt, 0u);
            EXPECT_EQ(tr.val, 64);
        }

        // DOM duplicate tag key parity using a raw JsonObject with duplicate "type" entries.
        base::JsonObject dup_obj;
        dup_obj.push_back("type", "note");
        dup_obj.push_back("dur", 12);
        dup_obj.push_back("type", "rest");
        const base::Json dup_dom(base::move(dup_obj));
        {
            TaggedResult dr{};
            base::JsonDecodeError derr;
            EXPECT_FALSE(base::detail::decode_tagged_dom(dup_dom.ref(), "type", tags, base::Optional<base::usize>(2), decode_alt_dom, &dr,
                                                         derr, /*allow_duplicate=*/false));
            EXPECT_EQ(derr.code, base::JsonErrorCode::DuplicateKey);
            EXPECT_EQ(derr.path, "type");
        }
        {
            TaggedResult dr{};
            base::JsonDecodeError derr;
            ASSERT_TRUE(base::detail::decode_tagged_dom(dup_dom.ref(), "type", tags, base::Optional<base::usize>(2), decode_alt_dom, &dr,
                                                        derr, /*allow_duplicate=*/true));
            EXPECT_EQ(dr.alt, 1u);
            EXPECT_EQ(dr.val, 12);
        }
    }
}

TEST(JsonNumericFastPathTest, EiselLemireAndZmijBitExactParity) {
    auto bits_of = [](double d) noexcept -> base::u64 { return __builtin_bit_cast(base::u64, d); };

    auto verify_double = [&](double d) {
        base::JsonWriter w;
        w.write_f64(d);
        const base::StrView out = w.view();

        // Char-exact parity against std::to_chars(..., std::chars_format::general).
        char ref_buf[64];
        const auto tc = std::to_chars(ref_buf, ref_buf + sizeof(ref_buf), d, std::chars_format::general);
        ASSERT_EQ(tc.ec, std::errc{});
        const base::StrView ref(ref_buf, static_cast<base::usize>(tc.ptr - ref_buf));
        ASSERT_EQ(out, ref) << "to_chars mismatch for bits=0x" << std::hex << bits_of(d);

        // Bit-exact round-trip through JsonReader::read_f64.
        base::JsonReader r(out);
        double rt = 0.0;
        ASSERT_TRUE(r.read_f64(rt) && r.expect_eof()) << "failed to re-parse: " << std::string(out.data(), out.size());
        ASSERT_EQ(bits_of(rt), bits_of(d)) << "round-trip mismatch for " << std::string(out.data(), out.size());

        // Bit-exact parse parity against std::from_chars.
        double std_rt = 0.0;
        const auto fc = std::from_chars(out.data(), out.data() + out.size(), std_rt);
        ASSERT_EQ(fc.ec, std::errc{});
        ASSERT_EQ(fc.ptr, out.data() + out.size());
        ASSERT_EQ(bits_of(rt), bits_of(std_rt));
    };

    // Exact general-format contract values, sci_exp boundaries, and ties.
    const std::pair<double, base::StrView> exact_cases[] = {
        {0.0, "0"},
        {-0.0, "-0"},
        {1.0, "1"},
        {-1.0, "-1"},
        {0.25, "0.25"},
        {0.5, "0.5"},
        {0.75, "0.75"},
        {100000.0, "100000"},
        {999999.0, "999999"},
        {999999.9, "999999.9"},
        {1000000.0, "1e+06"},
        {-1000000.0, "-1e+06"},
        {1234567.0, "1.234567e+06"},
        {0.0001, "0.0001"},
        {9.999999999999999e-5, "9.999999999999999e-05"},
        {1e-5, "1e-05"},
        {-1e-5, "-1e-05"},
        {0.1 + 0.2, "0.30000000000000004"},
        {1.2246961703534379e+17, "1.2246961703534379e+17"},
        {std::numeric_limits<double>::min(), "2.2250738585072014e-308"},
        {-std::numeric_limits<double>::min(), "-2.2250738585072014e-308"},
        {std::numeric_limits<double>::max(), "1.7976931348623157e+308"},
        {-std::numeric_limits<double>::max(), "-1.7976931348623157e+308"},
        {std::numeric_limits<double>::denorm_min(), "5e-324"},
        {-std::numeric_limits<double>::denorm_min(), "-5e-324"},
    };
    for (const auto &[val, expected_str] : exact_cases) {
        base::JsonWriter w;
        w.write_f64(val);
        EXPECT_EQ(w.view(), expected_str);
        verify_double(val);
    }

    // All powers of 10 (1e-323 .. 1e+308) and +/- 1 ULP, both signs.
    for (int exp = -323; exp <= 308; ++exp) {
        const std::string s = "1e" + std::to_string(exp);
        double p10 = 0.0;
        const auto fc = std::from_chars(s.data(), s.data() + s.size(), p10);
        ASSERT_EQ(fc.ec, std::errc{});
        const base::u64 base_b = bits_of(p10);
        for (int delta = -1; delta <= 1; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_b) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0x7FFu} << 52)) continue;
            verify_double(__builtin_bit_cast(double, static_cast<base::u64>(b)));
            verify_double(__builtin_bit_cast(double, static_cast<base::u64>(b) | (base::u64{1} << 63)));
        }
    }

    // All powers of 2 and +/- 2 ULPs (both signs), plus subnormals near 0 and DBL_MIN.
    for (base::u64 e = 0; e < 0x7FFu; ++e) {
        const base::u64 base_bits = e << 52;
        for (int delta = -2; delta <= 2; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_bits) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0x7FFu} << 52)) continue;
            verify_double(__builtin_bit_cast(double, static_cast<base::u64>(b)));
            verify_double(__builtin_bit_cast(double, static_cast<base::u64>(b) | (base::u64{1} << 63)));
        }
    }
    for (base::u64 sub = 1; sub <= 256; ++sub) {
        verify_double(__builtin_bit_cast(double, sub));
        verify_double(__builtin_bit_cast(double, sub | (base::u64{1} << 63)));
        const base::u64 hi_sub = (base::u64{1} << 52) - sub;
        verify_double(__builtin_bit_cast(double, hi_sub));
        verify_double(__builtin_bit_cast(double, hi_sub | (base::u64{1} << 63)));
    }

    // 100,000 deterministic random finite doubles covering normal, subnormal, fixed, scientific, and tie cases.
    base::u64 rng = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < 100000; ++i) {
        rng ^= rng >> 12;
        rng ^= rng << 25;
        rng ^= rng >> 27;
        const base::u64 bits = rng * 0x2545F4914F6CDD1DULL;
        if (((bits >> 52) & 0x7FFu) == 0x7FFu) continue;
        verify_double(__builtin_bit_cast(double, bits));
    }

    // Buffer-boundary stress: emit worst-case fixed (-0.00012345678901234567, 23B) and scientific (-DBL_MAX, 24B + 3B scratch)
    // across varying initial buffer offsets to verify ensure_space(kDoubleBufferSize) never overruns under ASan.
    for (base::usize pad = 0; pad <= 64; ++pad) {
        base::StrBuf sb;
        for (base::usize i = 0; i < pad; ++i) sb.push_back('x');
        base::JsonWriter w(sb);
        w.begin_array();
        w.write_f64(-std::numeric_limits<double>::max());
        w.write_f64(-0.00012345678901234567);
        w.write_f64(-123456.78901234567);
        w.write_f64(-std::numeric_limits<double>::denorm_min());
        w.end_array();
        const base::StrView tail = sb.view().substr(pad);
        EXPECT_EQ(tail, "[-1.7976931348623157e+308,-0.00012345678901234567,-123456.78901234567,-5e-324]");
    }

    // Adversarial decimal strings testing 20+ digits, many fraction zeros, truncation fallback, underflow, overflow.
    for (base::StrView lit : {
             "12345678901234567890",
             "12345678901234567895",
             "123456789012345678901234567890",
             "0.000000000000000000000001234567890123456789",
             "9007199254740991",
             "9007199254740992",
             "9007199254740993",
             "2.2250738585072014e-308",
             "2.225073858507201e-308",
             "1.7976931348623157e+308",
             "1e-324",
             "3e-324",
             "5e-324",
             "0.000000000000000000000e+999999",
             "-0.000000000000000000000e+999999",
         }) {
        base::JsonReader r(lit);
        double got = 0.0;
        ASSERT_TRUE(r.read_f64(got) && r.expect_eof()) << std::string(lit.data(), lit.size());
        double expected = 0.0;
        const auto fc = std::from_chars(lit.data(), lit.data() + lit.size(), expected);
        if (fc.ec == std::errc{}) {
            EXPECT_EQ(bits_of(got), bits_of(expected)) << std::string(lit.data(), lit.size());
        }
    }
    // Overflow must fail with NumberOutOfRange; underflow yields signed zero.
    {
        base::JsonReader r("1e400");
        double v = 0.0;
        EXPECT_FALSE(r.read_f64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    {
        base::JsonReader r("-1e-400");
        double v = 1.0;
        ASSERT_TRUE(r.read_f64(v));
        EXPECT_EQ(bits_of(v), bits_of(-0.0));
    }
}

TEST(JsonNumericFastPathTest, SwarIntegerBoundariesAndDelimiters) {
    const std::pair<base::StrView, base::i64> signed_ok[] = {
        {"0", 0},
        {"-0", 0},
        {"7", 7},
        {"-7", -7},
        {"99999999", 99999999LL},
        {"100000000", 100000000LL},
        {"-123456789", -123456789LL},
        {"99999999999999999", 99999999999999999LL},
        {"123456789012345678", 123456789012345678LL},
        {"9223372036854775807", std::numeric_limits<base::i64>::max()},
        {"-9223372036854775808", std::numeric_limits<base::i64>::min()},
    };
    for (const auto &[lit, expected] : signed_ok) {
        for (base::StrView suffix : {"", ",", "]", "}", " ", "\t", "\n"}) {
            std::string text(lit.data(), lit.size());
            text.append(suffix.data(), suffix.size());
            base::JsonReader r(base::StrView(text.data(), text.size()));
            base::i64 got = -1;
            ASSERT_TRUE(r.read_i64(got)) << text;
            EXPECT_EQ(got, expected) << text;
        }
    }
    for (base::StrView overflow_i64 : {"9223372036854775808", "-9223372036854775809", "99999999999999999999"}) {
        base::JsonReader r(overflow_i64);
        base::i64 v = 0;
        EXPECT_FALSE(r.read_i64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
    for (base::StrView bad_int : {"12345678.5", "12345678e1"}) {
        base::JsonReader r(bad_int);
        base::i64 v = 0;
        EXPECT_FALSE(r.read_i64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::ExpectedInt);
    }
    for (base::StrView malformed : {"12345678_0", "12345678x", "012345678"}) {
        base::JsonReader r(malformed);
        base::i64 v = 0;
        EXPECT_FALSE(r.read_i64(v));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::InvalidNumber);
    }
    {
        base::JsonReader r("18446744073709551615");
        base::u64 u = 0;
        ASSERT_TRUE(r.read_u64(u) && r.expect_eof());
        EXPECT_EQ(u, std::numeric_limits<base::u64>::max());
    }
    {
        base::JsonReader r("18446744073709551616");
        base::u64 u = 0;
        EXPECT_FALSE(r.read_u64(u));
        EXPECT_EQ(r.error().code, base::JsonErrorCode::NumberOutOfRange);
    }
}

TEST(JsonSimdStringTest, BoundaryLengthsEscapesUtf8AndWhitespace) {
    // Test clean ASCII, escapes, and multibyte UTF-8 across every length 0..70 (covering 8/16/23/32/64 boundaries).
    for (base::usize len = 0; len <= 70; ++len) {
        std::string plain(len, 'a');
        for (base::usize k = 0; k < len; ++k) plain[k] = static_cast<char>('a' + (k % 26));

        base::JsonWriter w;
        w.write_string(base::StrView(plain.data(), plain.size()));
        base::JsonReader r(w.view());
        base::String decoded;
        ASSERT_TRUE(r.read_string(decoded) && r.expect_eof()) << "len=" << len;
        EXPECT_EQ(decoded.view(), base::StrView(plain.data(), plain.size()));

        if (len > 0) {
            for (base::usize pos : {base::usize{0}, len / 2, len - 1}) {
                std::string with_esc = plain;
                with_esc[pos] = '\n';
                base::JsonWriter we;
                we.write_string(base::StrView(with_esc.data(), with_esc.size()));
                base::JsonReader re(we.view());
                base::String dec_esc;
                ASSERT_TRUE(re.read_string(dec_esc) && re.expect_eof());
                EXPECT_EQ(dec_esc.view(), base::StrView(with_esc.data(), with_esc.size()));

                // Invalid UTF-8 byte at boundary must be rejected on parse and replaced with U+FFFD on write.
                std::string bad_utf8 = plain;
                bad_utf8[pos] = '\xFF';
                base::JsonWriter wu;
                wu.write_string(base::StrView(bad_utf8.data(), bad_utf8.size()));
                EXPECT_TRUE(wu.view().find("\xEF\xBF\xBD").has_value());

                std::string raw_quoted = "\"";
                raw_quoted.append(bad_utf8);
                raw_quoted.push_back('"');
                base::JsonReader ru(base::StrView(raw_quoted.data(), raw_quoted.size()));
                base::String sink;
                EXPECT_FALSE(ru.read_string(sink));
                EXPECT_EQ(ru.error().code, base::JsonErrorCode::InvalidUtf8);
            }
        }
    }

    // Long escaped string (> 512-byte stack staging buffer in read_string).
    {
        std::string big;
        for (int i = 0; i < 80; ++i) big += "line\"\\/\t\n\x1f\xE4\xB8\xAD\xF0\x9D\x84\x9E";
        base::JsonWriter w;
        w.write_string(base::StrView(big.data(), big.size()));
        base::JsonReader r(w.view());
        base::String decoded;
        ASSERT_TRUE(r.read_string(decoded) && r.expect_eof());
        EXPECT_EQ(decoded.view(), base::StrView(big.data(), big.size()));
    }

    // Whitespace skip across 0..40 bytes with mixed whitespace and non-ws control byte stop.
    for (base::usize n = 0; n <= 40; ++n) {
        std::string s;
        const char ws_chars[4] = {' ', '\t', '\n', '\r'};
        for (base::usize i = 0; i < n; ++i) s.push_back(ws_chars[i & 3]);
        s.push_back('\x01');
        base::JsonReader r(base::StrView(s.data(), s.size()));
        r.skip_ws();
        EXPECT_EQ(r.offset(), n);
    }
}

TEST(JsonNumericFastPathTest, RoundingModeIndependenceCancellingExponentsAndConstViewThreadSafety) {
    // 1. Eisel-Lemire float parsing must be independent of active FP rounding mode (matches std::from_chars).
    const int saved_round = std::fegetround();
    auto restore_round = base::make_defer([saved_round]() noexcept { (void) std::fesetround(saved_round); });

    const char *inputs[] = {
        "0.1", "0.2", "0.3", "-0.1", "1e-5", "123.456789", "1e22", "-3.141592653589793", "5e-324", "1.7976931348623157e308"};
    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    for (const char *s : inputs) {
        ASSERT_EQ(std::fesetround(FE_TONEAREST), 0);
        double ref = 0.0;
        const std::string_view sv(s);
        ASSERT_EQ(std::from_chars(sv.data(), sv.data() + sv.size(), ref).ec, std::errc{});
        const base::u64 ref_bits = __builtin_bit_cast(base::u64, ref);

        for (int mode : modes) {
            ASSERT_EQ(std::fesetround(mode), 0);
            base::JsonReader r(base::StrView(sv.data(), sv.size()));
            base::f64 got = 0.0;
            ASSERT_TRUE(r.read_f64(got) && r.expect_eof()) << s << " mode=" << mode;
            EXPECT_EQ(__builtin_bit_cast(base::u64, got), ref_bits) << s << " mode=" << mode;

            auto dom = base::parse_json(base::StrView(sv.data(), sv.size()));
            ASSERT_TRUE(dom.has_value()) << s << " mode=" << mode;
            EXPECT_EQ(__builtin_bit_cast(base::u64, dom->f64_or()), ref_bits) << s << " mode=" << mode;
        }
    }
    (void) std::fesetround(saved_round);

    // 2. Large cancelling fractional zeros + explicit exponent must not lose precision to clamping.
    {
        std::string cancel_frac = "0.";
        cancel_frac.append(1000000, '0');
        cancel_frac += "1e1000000";
        base::JsonReader r(base::StrView(cancel_frac.data(), cancel_frac.size()));
        base::f64 got = 0.0;
        ASSERT_TRUE(r.read_f64(got) && r.expect_eof());
        EXPECT_EQ(__builtin_bit_cast(base::u64, got), __builtin_bit_cast(base::u64, 0.1));

        auto dom = base::parse_json(base::StrView(cancel_frac.data(), cancel_frac.size()));
        ASSERT_TRUE(dom.has_value());
        EXPECT_EQ(__builtin_bit_cast(base::u64, dom->f64_or()), __builtin_bit_cast(base::u64, 0.1));
    }
    {
        std::string cancel_int = "1";
        cancel_int.append(1000000, '0');
        cancel_int += "e-1000001";
        base::JsonReader r(base::StrView(cancel_int.data(), cancel_int.size()));
        base::f64 got = 0.0;
        ASSERT_TRUE(r.read_f64(got) && r.expect_eof());
        EXPECT_EQ(__builtin_bit_cast(base::u64, got), __builtin_bit_cast(base::u64, 0.1));
    }

    // 3. Concurrent const JsonWriter::view() calls on a finished writer must be data-race-free (verified under TSan).
    {
        base::JsonWriter w;
        w.begin_object();
        w.key("msg");
        w.write_string("hello");
        w.key("num");
        w.write_i64(42);
        w.end_object();

        const base::JsonWriter &cw = w;
        base::String s1;
        base::String s2;
        base::Thread t1([&]() { s1 = base::String(cw.view()); });
        base::Thread t2([&]() { s2 = base::String(cw.view()); });
        t1.join();
        t2.join();
        EXPECT_EQ(s1.view(), R"({"msg":"hello","num":42})");
        EXPECT_EQ(s2.view(), R"({"msg":"hello","num":42})");
    }
}

TEST(JsonWriterTest, DomPrettyParityPreReserveAndMultiEscapeDrain) {
    // Independent streaming reference using manual JsonWriter methods (does not invoke write_dom).
    auto stream_reference = [](base::JsonWriter &w, const base::Json &node, auto &self) -> void {
        switch (node.kind()) {
            case base::JsonKind::Null: w.write_null(); break;
            case base::JsonKind::Bool: w.write_bool(node.bool_or()); break;
            case base::JsonKind::Int: w.write_i64(node.i64_or()); break;
            case base::JsonKind::Uint: w.write_u64(node.u64_or()); break;
            case base::JsonKind::Double: w.write_f64(node.f64_or()); break;
            case base::JsonKind::String: w.write_string(node.str_or()); break;
            case base::JsonKind::Array: {
                w.begin_array();
                for (const base::Json &elem : node.elements()) {
                    self(w, elem, self);
                }
                w.end_array();
                break;
            }
            case base::JsonKind::Object: {
                w.begin_object();
                const base::JsonObject &obj = *node.try_object();
                if (w.options().sort_keys && !obj.is_sorted() && obj.size() > 1) {
                    const auto *entries = obj.data();
                    base::SmallVec<base::usize, 16> order;
                    for (base::usize i = 0; i < obj.size(); ++i) order.push_back(i);
                    base::sort(order.begin(), order.end(), [entries](base::usize a, base::usize b) noexcept {
                        const int cmp = entries[a].first.view().compare(entries[b].first.view());
                        return cmp != 0 ? (cmp < 0) : (a < b);
                    });
                    for (base::usize idx : order) {
                        w.key(entries[idx].first.view());
                        self(w, entries[idx].second, self);
                    }
                } else {
                    for (const auto &[k, v] : obj) {
                        w.key(k.view());
                        self(w, v, self);
                    }
                }
                w.end_object();
                break;
            }
        }
    };

    base::JsonObject inner;
    inner["z"] = "line1\nline2\"quoted\"\\slash/del\x7F\x01";
    inner["a"] = base::Json(base::JsonArray{});
    inner["m"] = base::Json(base::JsonObject{});
    inner["num"] = 123.5;

    base::JsonObject deep_empty_obj = base::JsonObject::sorted();
    deep_empty_obj.set("alpha", true);
    deep_empty_obj.set("beta", nullptr);

    base::JsonArray arr;
    arr.push_back(base::Json(base::move(inner)));
    arr.push_back(base::Json(base::move(deep_empty_obj)));
    arr.push_back(base::Json(base::JsonArray{}));
    arr.push_back(base::Json(static_cast<base::u64>(18446744073709551615ULL)));
    arr.push_back(base::Json(static_cast<base::i64>(-9223372036854775807LL - 1)));
    arr.push_back(base::Json("\xFF\xE2\x82!"));

    base::JsonObject root;
    root["items"] = base::Json(base::move(arr));
    root["empty_arr"] = base::Json(base::JsonArray{});
    root["empty_obj"] = base::Json(base::JsonObject{});
    root["k/1"] = "ok";
    const base::Json dom(base::move(root));

    // Bit-exact parity across indent levels (including >16-space deep indent), sort_keys, escape_slash, escape_del, repair_invalid_utf8.
    for (int indent : {-1, 0, 1, 2, 4, 20}) {
        for (bool sort_keys : {false, true}) {
            for (bool esc_slash : {false, true}) {
                for (bool esc_del : {false, true}) {
                    for (bool repair : {true, false}) {
                        const base::JsonWriteOptions opts{
                            .indent = indent,
                            .escape_slash = esc_slash,
                            .escape_del = esc_del,
                            .repair_invalid_utf8 = repair,
                            .sort_keys = sort_keys,
                        };
                        base::JsonWriter ref_w(opts);
                        stream_reference(ref_w, dom, stream_reference);
                        const base::String expected = ref_w.take();
                        const base::String actual = base::dump_json(dom, opts);
                        EXPECT_EQ(actual, expected) << "indent=" << indent << " sort=" << sort_keys;

                        // Also verify write_dom nested inside an existing writer + external StrBuf prefix + const view().
                        base::StrBuf ext_ref;
                        ext_ref.append("p=");
                        base::JsonWriter w_ref(ext_ref, opts);
                        w_ref.begin_object();
                        w_ref.key("head");
                        w_ref.write_int(1);
                        w_ref.key("dom");
                        stream_reference(w_ref, dom, stream_reference);
                        w_ref.key("empty");
                        w_ref.begin_array();
                        w_ref.end_array();
                        w_ref.end_object();

                        base::StrBuf ext_act;
                        ext_act.append("p=");
                        base::JsonWriter w_act(ext_act, opts);
                        w_act.begin_object();
                        w_act.key("head");
                        w_act.write_int(1);
                        w_act.key("dom");
                        w_act.write_dom(dom);
                        w_act.key("empty");
                        w_act.write_dom(base::Json::array());
                        w_act.end_object();

                        EXPECT_EQ(w_act.view(), w_ref.view());
                        EXPECT_EQ(ext_act.view(), ext_ref.view());
                    }
                }
            }
        }
    }

    // Multi-escape bit-drain across 16B/32B SIMD boundaries, dense escapes, and UTF-8 sequences crossing chunk boundaries.
    {
        for (base::usize prefix = 0; prefix <= 34; ++prefix) {
            // 1. Dense ASCII escapes at varying gaps (0, 1, 2, 7, 15).
            std::string dense(prefix, 'a');
            dense += "\"\\\n\t\r\b\f\x01x\"yy\\zzz\x1f"
                     "0123456789abcde\"\\";
            for (bool repair : {true, false}) {
                base::JsonWriter w({.repair_invalid_utf8 = repair});
                w.write_string(base::StrView(dense.data(), dense.size()));
                base::JsonReader r(w.view());
                base::String out;
                ASSERT_TRUE(r.read_string(out) && r.expect_eof()) << "prefix=" << prefix;
                EXPECT_EQ(out.view(), base::StrView(dense.data(), dense.size()));
            }

            // 2. Multi-byte UTF-8 sequences crossing 16-byte / 32-byte boundaries followed by escapes in the same/next chunk.
            std::string utf8_cross(prefix, 'b');
            utf8_cross += "\xF0\x9D\x84\x9E\"mid\xE4\xB8\xAD\\end\xC3\xA9\n";
            utf8_cross.append(20, 'c');
            {
                base::JsonWriter w({.repair_invalid_utf8 = true});
                w.write_string(base::StrView(utf8_cross.data(), utf8_cross.size()));
                base::JsonReader r(w.view());
                base::String out;
                ASSERT_TRUE(r.read_string(out) && r.expect_eof()) << "utf8 prefix=" << prefix;
                EXPECT_EQ(out.view(), base::StrView(utf8_cross.data(), utf8_cross.size()));
            }

            // 3. Invalid UTF-8 bytes crossing 16-byte / 32-byte boundaries alongside escapes.
            std::string bad_cross(prefix, 'k');
            bad_cross += "\xE2\x82\"after\xFF\\tail\x01";
            {
                const base::String got = base::dump_json(base::Json(base::StrView(bad_cross.data(), bad_cross.size())));
                EXPECT_TRUE(base::is_valid_utf8(got)) << "bad prefix=" << prefix;
                auto parsed = base::parse_json(got);
                ASSERT_TRUE(parsed.has_value()) << "bad prefix=" << prefix;
                std::string expected(prefix, 'k');
                expected += "\xEF\xBF\xBD\"after\xEF\xBF\xBD\\tail\x01";
                EXPECT_EQ(parsed->try_str(), base::Optional<base::StrView>(base::StrView(expected.data(), expected.size())));

                const base::String got_raw =
                    base::dump_json(base::Json(base::StrView(bad_cross.data(), bad_cross.size())), {.repair_invalid_utf8 = false});
                std::string expected_raw = "\"";
                expected_raw.append(prefix, 'k');
                expected_raw += "\xE2\x82\\\"after\xFF\\\\tail\\u0001\"";
                EXPECT_EQ(got_raw.view(), base::StrView(expected_raw.data(), expected_raw.size()));
            }
        }
    }

    // Pre-reserve smoke check on large root String (ASCII + heavy escapes) and large Array/Object (compact & pretty).
    {
        base::String big_ascii = base::String::repeated('A', 128 * 1024);
        const base::String dumped_ascii = base::dump_json(base::Json(big_ascii));
        EXPECT_EQ(dumped_ascii.size(), big_ascii.size() + 2);
        EXPECT_EQ(dumped_ascii.view().substr(1, big_ascii.size()), big_ascii.view());

        std::string big_esc;
        big_esc.reserve(64 * 1024);
        for (int i = 0; i < 8192; ++i) big_esc += "a\"b\\c\nd\t";
        const base::String dumped_esc = base::dump_json(base::Json(base::StrView(big_esc.data(), big_esc.size())));
        auto parsed_esc = base::parse_json(dumped_esc);
        ASSERT_TRUE(parsed_esc.has_value());
        EXPECT_EQ(parsed_esc->str_or(), base::StrView(big_esc.data(), big_esc.size()));

        base::JsonObject big_obj;
        for (int i = 0; i < 200; ++i) {
            big_obj[base::format("key_{:03d}", i)] = i;
        }
        const base::Json big_dom(base::move(big_obj));
        const base::String big_compact = base::dump_json(big_dom);
        const base::String big_pretty = base::dump_json(big_dom, {.indent = 2});
        auto p_c = base::parse_json(big_compact);
        auto p_p = base::parse_json(big_pretty);
        ASSERT_TRUE(p_c.has_value() && p_p.has_value());
        EXPECT_TRUE(base::json_equal(big_dom, *p_c, true));
        EXPECT_TRUE(base::json_equal(big_dom, *p_p, true));
    }

    // Skewed DOM pre_reserve_dom cap: must not extrapolate 4 samples into GB OOM.
    {
        base::JsonArray skewed;
        skewed.reserve(4096);
        skewed.push_back(base::Json(base::String::repeated('Z', 1u << 20)));
        for (int i = 1; i < 4096; ++i) skewed.push_back(base::Json(nullptr));
        const base::String out = base::dump_json(base::Json(base::move(skewed)));
        EXPECT_EQ(out.size(), 2u + (1u << 20) + 2u + 4095u * 5u);
        EXPECT_LE(out.capacity(), (4u << 20) + 64u);

        base::JsonArray sub;
        sub.reserve(10000);
        sub.push_back(base::Json(base::String::repeated('Q', 10240)));
        for (int i = 1; i < 10000; ++i) sub.push_back(base::Json(nullptr));

        base::JsonArray skewed_nested;
        skewed_nested.reserve(4096);
        skewed_nested.push_back(base::Json(base::move(sub)));
        for (int i = 1; i < 4096; ++i) skewed_nested.push_back(base::Json(base::JsonArray{}));
        const base::String out_nested = base::dump_json(base::Json(base::move(skewed_nested)));
        EXPECT_EQ(out_nested.size(), 2u + (2u + 10242u + 9999u * 5u) + 4095u * 3u);
        EXPECT_LE(out_nested.capacity(), (4u << 20) + 64u);
    }
}

} // namespace
