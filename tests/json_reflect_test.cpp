#include <base/json_reflect.h>

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <base/reflect.h>
#include <gtest/gtest.h>

namespace reflect_link_test {

struct SharedLinkRecord {
    base::String label{};
    base::i32 count = 0;
    base::Optional<base::f64> weight{};

    bool operator==(const SharedLinkRecord &) const = default;
};

base::StrView tu2_field_name_0() noexcept;
base::StrView tu2_field_name_1() noexcept;
const base::Array<base::StrView, 3> *tu2_field_names_ptr() noexcept;
base::String tu2_encode_shared(const SharedLinkRecord &rec);
base::Expected<SharedLinkRecord, base::JsonDecodeError> tu2_decode_shared(base::StrView text);
base::Json tu2_encode_shared_dom(const SharedLinkRecord &rec);
base::Expected<SharedLinkRecord, base::JsonDecodeError> tu2_decode_shared_dom(base::JsonRef ref);

} // namespace reflect_link_test

namespace jrt {

struct EmptyStruct {
    bool operator==(const EmptyStruct &) const = default;
};

struct NonConstexprAgg {
    NonConstexprAgg() {}

    int x = 0;
};

union TestUnion {
    int a;
    double b;
};

struct Point {
    base::i32 x = 0;
    base::i32 y = 0;

    bool operator==(const Point &) const = default;
};

struct NestedStruct {
    base::String name{};
    Point origin{};
    base::Array<base::i32, 3> rgb{};

    bool operator==(const NestedStruct &) const = default;
};

struct BaseContainersDoc {
    bool active = false;
    base::i8 tiny_s = 0;
    base::u8 tiny_u = 0;
    base::i32 count = 0;
    base::u64 big = 0;
    base::f32 ratio = 0.0f;
    base::f64 score = 0.0;
    base::String title{};
    base::Vec<Point> points{};
    base::SmallVec<base::i32, 4> nums{};
    base::Array<base::i32, 2> pair_arr{};
    base::Optional<base::String> subtitle{};
    base::JsonNullable<base::i32> patch_id{};
    base::Json extra{};
    base::JsonRaw raw_payload{};
    base::JsonKvMap<base::i32> ordered_scores{};

    bool operator==(const BaseContainersDoc &) const = default;
};

struct StdContainersDoc {
    std::string name{};
    std::vector<int> values{};
    std::optional<std::string> tag{};
    std::vector<std::pair<std::string, int>> meta{};

    bool operator==(const StdContainersDoc &) const = default;
};

struct TreeNode {
    base::String name{};
    std::vector<TreeNode> children{};

    bool operator==(const TreeNode &) const = default;
};

class PrivateRecord {
    base::i32 id_ = 0;
    base::String label_{"default-label"};

    friend struct base::JsonMeta<PrivateRecord>;

public:
    PrivateRecord() = default;

    PrivateRecord(base::i32 id, base::String label) : id_(id), label_(base::move(label)) {}

    base::i32 id() const noexcept { return id_; }

    base::StrView label() const noexcept { return label_.view(); }

    bool operator==(const PrivateRecord &) const = default;
};

struct CamelAndMods {
    base::i32 line_order = 0;
    bool default_ = false;
    base::String class_{};
    base::i32 renamed_field = 0;
    base::i32 with_default = 42;
    base::Optional<base::i32> opt_omit{};
    base::Optional<base::i32> opt_null{};
    base::i32 skipped_cache = 99;

    bool operator==(const CamelAndMods &) const = default;
};

struct PolicyKeepAndSkip {
    base::i32 a = 10;
    base::i32 b = 25;

    bool operator==(const PolicyKeepAndSkip &) const = default;
};

struct PolicyIgnoreKeys {
    base::i32 value = 0;

    bool operator==(const PolicyIgnoreKeys &) const = default;
};

struct PolicyDupLastWins {
    base::i32 x = 0;
    base::Vec<base::i32> list{};

    bool operator==(const PolicyDupLastWins &) const = default;
};

struct PolicySorted {
    base::i32 zebra = 1;
    base::i32 alpha = 2;
    base::i32 middle = 3;

    bool operator==(const PolicySorted &) const = default;
};

struct PolicyEmitNullAll {
    base::Optional<base::i32> a{};
    base::Optional<base::String> b{};

    bool operator==(const PolicyEmitNullAll &) const = default;
};

struct ConstTagEvent {
    base::i32 tick = 0;
    base::String label{};

    bool operator==(const ConstTagEvent &) const = default;
};

struct WriteOnlyViewDoc {
    base::StrView key{};
    base::i32 val = 0;
};

struct ItemCount {
    base::i32 count = 0;
    bool operator==(const ItemCount &) const = default;
};

struct OuterItems {
    base::Vec<ItemCount> items{};
    bool operator==(const OuterItems &) const = default;
};

struct SmallInts {
    base::i8 s8 = 0;
    base::u8 u8v = 0;
    base::i32 s32 = 0;
    base::u32 u32v = 0;
    base::i64 s64 = 0;
    base::u64 u64v = 0;

    bool operator==(const SmallInts &) const = default;
};

enum class Color : base::u8 { Red, Green, Blue };

enum class NoteDur : base::i32 { Whole = 1, Half = 2, Quarter = 4, Eighth = 8 };

struct EnumHolder {
    Color color = Color::Red;
    NoteDur dur = NoteDur::Quarter;

    bool operator==(const EnumHolder &) const = default;
};

// Tagged union without const_tag on alternatives.
struct Cat {
    base::String name{};
    bool operator==(const Cat &) const = default;
};

struct Dog {
    base::i32 age = 0;
    bool operator==(const Dog &) const = default;
};

using Pet = std::variant<Cat, Dog>;

// Tagged union with const_tag on alternatives.
struct NoteEvent {
    base::i32 pitch = 60;
    bool operator==(const NoteEvent &) const = default;
};

struct RestEvent {
    base::i32 duration = 4;
    bool operator==(const RestEvent &) const = default;
};

using ScoreEvent = std::variant<NoteEvent, RestEvent>;

// Tagged union with untagged default alternative.
struct SpecialOp {
    base::String code{};
    bool operator==(const SpecialOp &) const = default;
};

struct PlainOp {
    base::i32 count = 0;
    bool operator==(const PlainOp &) const = default;
};

using AnyOp = std::variant<SpecialOp, PlainOp>;

struct DefaultAltA {
    base::String name{};
    bool operator==(const DefaultAltA &) const = default;
};

struct DefaultAltB {
    base::i32 id = 0;
    bool operator==(const DefaultAltB &) const = default;
};

using DefaultTaggedUnion = std::variant<DefaultAltA, DefaultAltB>;

struct ShortAltA {
    base::String code{};
    bool operator==(const ShortAltA &) const = default;
};

struct ShortAltB {
    base::i32 val = 0;
    bool operator==(const ShortAltB &) const = default;
};

using ShortTagUnion = std::variant<ShortAltA, ShortAltB>;

struct OpEnvelope {
    base::Vec<AnyOp> ops{};
    bool operator==(const OpEnvelope &) const = default;
};

// Untagged by_kind variants.
using StrOrInt = std::variant<base::String, base::i32>;
using StrOrDouble = std::variant<base::String, base::f64>;
using MultiKind = std::variant<bool, base::i32, base::f64, base::String, base::Vec<base::i32>, Point>;

// KV-map fields via json_kv_map modifier.
struct KvMapHolder {
    base::Vec<base::Pair<base::String, base::i32>> base_map{};
    std::vector<std::pair<std::string, base::i32>> std_map{};

    bool operator==(const KvMapHolder &) const = default;
};

// Custom JsonCodec leaf type.
struct Fraction {
    base::i32 num = 0;
    base::i32 den = 1;

    bool operator==(const Fraction &) const = default;
};

struct Meter {
    Fraction signature{};
    bool operator==(const Meter &) const = default;
};

// Constraints & cross-field validate.
struct ConstrainedConfig {
    base::i32 min_val = 0;
    base::i32 max_val = 10;
    base::u8 level = 1;
    base::f64 gain = 0.0;
    base::String title{};
    base::Vec<base::i32> tags{};
    base::String code{};
    base::i32 even_num = 0;
    base::Optional<base::i32> opt_percent{};
    base::Optional<base::String> opt_note{};
    base::JsonNullable<base::i32> nullable_rank{};

    bool operator==(const ConstrainedConfig &) const = default;
};

} // namespace jrt

namespace base {

template <>
struct JsonMeta<jrt::StdContainersDoc> {
    static constexpr auto fields = base::json_fields(base::json_field(&jrt::StdContainersDoc::meta, base::json_kv_map));
};

template <>
struct JsonMeta<jrt::PrivateRecord> {
    static constexpr auto fields =
        base::json_fields(base::json_field(&jrt::PrivateRecord::id_, base::json_key("id")),
                          base::json_field(&jrt::PrivateRecord::label_, base::json_key("label"), base::json_default));
};

template <>
struct JsonMeta<jrt::CamelAndMods> {
    static constexpr auto rename = base::JsonCase::Camel;
    static constexpr auto fields = base::json_fields(base::json_field(&jrt::CamelAndMods::renamed_field, base::json_key("wireName")),
                                                     base::json_field(&jrt::CamelAndMods::with_default, base::json_default),
                                                     base::json_field(&jrt::CamelAndMods::opt_null, base::json_emit_null),
                                                     base::json_field(&jrt::CamelAndMods::skipped_cache, base::json_skip));
};

template <>
struct JsonMeta<jrt::PolicyKeepAndSkip> {
    static constexpr auto missing = base::JsonMissingPolicy::Keep;
    static constexpr auto unknown = base::JsonUnknownPolicy::Skip;
};

template <>
struct JsonMeta<jrt::PolicyIgnoreKeys> {
    static constexpr auto ignore = base::Array<base::StrView, 2>{"_c", "_x"};
};

template <>
struct JsonMeta<jrt::PolicyDupLastWins> {
    static constexpr auto duplicate = base::JsonDuplicatePolicy::LastWins;
};

template <>
struct JsonMeta<jrt::PolicySorted> {
    static constexpr auto order = base::JsonFieldOrder::Sorted;
};

template <>
struct JsonMeta<jrt::PolicyEmitNullAll> {
    static constexpr bool emit_null_optionals = true;
};

template <>
struct JsonMeta<jrt::ConstTagEvent> {
    static constexpr auto const_tag = base::Pair<base::StrView, base::StrView>{"type", "event"};
};

template <>
struct JsonEnum<jrt::Color> {
    static constexpr auto table = base::Array{
        base::Pair{base::StrView("red"), jrt::Color::Red},
        base::Pair{base::StrView("green"), jrt::Color::Green},
        base::Pair{base::StrView("blue"), jrt::Color::Blue},
    };
};

template <>
struct JsonEnum<jrt::NoteDur> {
    static constexpr auto table = base::Array{
        base::Pair{base::i64(1), jrt::NoteDur::Whole},
        base::Pair{base::i64(2), jrt::NoteDur::Half},
        base::Pair{base::i64(4), jrt::NoteDur::Quarter},
        base::Pair{base::i64(8), jrt::NoteDur::Eighth},
    };
};

template <>
struct JsonMeta<jrt::Pet> {
    static constexpr auto tag = base::json_tag("kind", base::Array<base::StrView, 2>{"cat", "dog"});
};

template <>
struct JsonMeta<jrt::NoteEvent> {
    static constexpr auto const_tag = base::Pair<base::StrView, base::StrView>{"type", "note"};
};

template <>
struct JsonMeta<jrt::RestEvent> {
    static constexpr auto const_tag = base::Pair<base::StrView, base::StrView>{"type", "rest"};
};

template <>
struct JsonMeta<jrt::ScoreEvent> {
    static constexpr auto tag = base::json_tag("type", base::Array<base::StrView, 2>{"note", "rest"});
};

template <>
struct JsonMeta<jrt::AnyOp> {
    static constexpr auto tag = base::json_tag("type", base::Array<base::StrView, 2>{"special", ""});
    static constexpr base::Optional<base::usize> untagged_index = 1;
};

template <>
struct JsonMeta<jrt::DefaultTaggedUnion> {
    static constexpr auto tag = base::json_tag("type", base::Array<base::StrView, 2>{"a", "b"}, base::usize(0));
};

template <>
struct JsonMeta<jrt::ShortTagUnion> {
    static constexpr auto tag = base::json_tag("type", base::Array<base::StrView, 1>{"special"}, base::usize(1));
};

template <>
struct JsonMeta<jrt::StrOrInt> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::StrOrDouble> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::MultiKind> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::KvMapHolder> {
    static constexpr auto fields = base::json_fields(base::json_field(&jrt::KvMapHolder::base_map, base::json_kv_map),
                                                     base::json_field(&jrt::KvMapHolder::std_map, base::json_kv_map));
};

template <>
struct JsonCodec<jrt::Fraction> {
    static bool parse_str(base::StrView sv, jrt::Fraction &out, base::usize err_offset, base::JsonDecodeError &err) {
        const base::usize slash = sv.find('/');
        if (slash == base::StrView::npos || slash == 0 || slash + 1 >= sv.size()) {
            err.code = base::JsonErrorCode::ConstraintViolated;
            err.offset = err_offset;
            err.detail.assign("fraction must be formatted as num/den");
            return false;
        }
        auto parse_i32 = [](base::StrView part, base::i32 &dst) -> bool {
            if (part.empty()) return false;
            bool neg = false;
            base::usize i = 0;
            if (part[0] == '-') {
                neg = true;
                i = 1;
            }
            if (i >= part.size()) return false;
            base::i64 acc = 0;
            for (; i < part.size(); ++i) {
                if (part[i] < '0' || part[i] > '9') return false;
                acc = acc * 10 + (part[i] - '0');
                if (acc > 1000000) return false;
            }
            dst = static_cast<base::i32>(neg ? -acc : acc);
            return true;
        };
        base::i32 n = 0;
        base::i32 d = 0;
        if (!parse_i32(sv.substr(0, slash), n) || !parse_i32(sv.substr(slash + 1), d)) {
            err.code = base::JsonErrorCode::ConstraintViolated;
            err.offset = err_offset;
            err.detail.assign("invalid fraction integers");
            return false;
        }
        if (d <= 0) {
            err.code = base::JsonErrorCode::ConstraintViolated;
            err.offset = err_offset;
            err.detail.assign("fraction denominator must be positive");
            return false;
        }
        out = jrt::Fraction{n, d};
        return true;
    }

    static bool read(base::JsonReader &r, jrt::Fraction &out, base::JsonDecodeError &err) {
        r.skip_ws();
        const base::usize start = r.offset();
        base::String s;
        if (!r.read_string(s)) return false;
        return parse_str(s.view(), out, start, err);
    }

    static bool read_dom(base::JsonRef ref, jrt::Fraction &out, base::JsonDecodeError &err) {
        const auto s = ref.try_str();
        if (!s) {
            err.code = base::JsonErrorCode::ExpectedString;
            err.offset = 0;
            err.detail.assign("expected fraction string");
            return false;
        }
        return parse_str(*s, out, 0, err);
    }

    static void write(base::JsonWriter &w, const jrt::Fraction &val) { w.write_string(base::format("{}/{}", val.num, val.den).view()); }
};

template <>
struct JsonMeta<jrt::ConstrainedConfig> {
    static constexpr auto fields = base::json_fields(
        base::json_field(&jrt::ConstrainedConfig::level, base::json_range(1, 10)),
        base::json_field(&jrt::ConstrainedConfig::gain, base::json_range(-12.5, 12.5)),
        base::json_field(&jrt::ConstrainedConfig::title, base::json_non_empty, base::json_max_chars(4)),
        base::json_field(&jrt::ConstrainedConfig::tags, base::json_non_empty),
        base::json_field(&jrt::ConstrainedConfig::code, base::json_check([](const base::String &s) -> base::StrView {
            return s.starts_with("EN-") ? base::StrView{} : base::StrView("code must start with EN-");
        })),
        base::json_field(&jrt::ConstrainedConfig::even_num, base::json_check([](const base::i32 &v) -> bool { return (v % 2) == 0; })),
        base::json_field(&jrt::ConstrainedConfig::opt_percent, base::json_range(0, 100)),
        base::json_field(&jrt::ConstrainedConfig::opt_note, base::json_non_empty, base::json_max_chars(2)),
        base::json_field(&jrt::ConstrainedConfig::nullable_rank, base::json_range(1, 5)));

    static bool validate(const jrt::ConstrainedConfig &cfg, base::JsonDecodeError &err) {
        if (cfg.min_val > cfg.max_val) {
            err.code = base::JsonErrorCode::ConstraintViolated;
            err.detail.assign("min_val must be <= max_val");
            return false;
        }
        return true;
    }
};

} // namespace base

namespace {

// Static reflection checks.
static_assert(base::reflect::ConstexprExemplar<jrt::EmptyStruct>);
static_assert(base::reflect::field_count<jrt::EmptyStruct> == 0);
static_assert(base::reflect::field_names<jrt::EmptyStruct>().empty());

static_assert(!base::reflect::ConstexprExemplar<jrt::NonConstexprAgg>);
static_assert(!base::reflect::AggregateClass<jrt::TestUnion>);
static_assert(!base::reflect::AggregateClass<int[4]>);
static_assert(!base::reflect::AggregateClass<int>);

static_assert(base::reflect::ConstexprExemplar<jrt::NestedStruct>);
static_assert(base::reflect::field_count<jrt::NestedStruct> == 3);
static_assert(base::reflect::field_name<jrt::NestedStruct, 0>() == "name");
static_assert(base::reflect::field_name<jrt::NestedStruct, 1>() == "origin");
static_assert(base::reflect::field_name<jrt::NestedStruct, 2>() == "rgb");
static_assert(base::reflect::field_index_of(&jrt::NestedStruct::origin) == 1);

static_assert(base::reflect::ConstexprExemplar<jrt::BaseContainersDoc>);
static_assert(base::reflect::ConstexprExemplar<jrt::StdContainersDoc>);

TEST(ReflectTest, FixedStrAndFieldEnumeration) {
    constexpr base::FixedStr s("hello");
    static_assert(s.size() == 5);
    static_assert(!s.empty());
    static_assert(s.view() == "hello");
    EXPECT_EQ(s.view(), "hello");

    jrt::NestedStruct ns{"box", jrt::Point{3, 4}, {10, 20, 30}};
    base::Vec<base::String> seen_names;
    base::usize idx_sum = 0;
    base::reflect::for_each_field(ns, [&](auto idx, base::StrView name, auto &field) {
        seen_names.push_back(base::String(name));
        idx_sum += static_cast<base::usize>(idx);
        if constexpr (idx == 1) {
            field.x += 7;
        }
    });
    ASSERT_EQ(seen_names.size(), 3u);
    EXPECT_EQ(seen_names[0].view(), "name");
    EXPECT_EQ(seen_names[1].view(), "origin");
    EXPECT_EQ(seen_names[2].view(), "rgb");
    EXPECT_EQ(idx_sum, 3u);
    EXPECT_EQ(ns.origin.x, 10);

    const int visited = base::reflect::visit_fields(ns.origin, [](int x, int y) { return x * 10 + y; });
    EXPECT_EQ(visited, 104);

    jrt::EmptyStruct empty{};
    int calls = 0;
    base::reflect::for_each_field(empty, [&](auto, base::StrView, auto &) { ++calls; });
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(base::reflect::visit_fields(empty, []() { return 99; }), 99);
}

TEST(ReflectTest, TwoTranslationUnitLinkage) {
    EXPECT_EQ(reflect_link_test::tu2_field_name_0(), (base::reflect::field_name<reflect_link_test::SharedLinkRecord, 0>()));
    EXPECT_EQ(reflect_link_test::tu2_field_name_1(), (base::reflect::field_name<reflect_link_test::SharedLinkRecord, 1>()));
    EXPECT_EQ(reflect_link_test::tu2_field_names_ptr(), &base::reflect::field_names<reflect_link_test::SharedLinkRecord>());

    reflect_link_test::SharedLinkRecord orig{base::String("cross-tu"), 77, base::Optional<base::f64>(1.25)};
    const base::String wire_tu1 = base::to_json(orig);
    const base::String wire_tu2 = reflect_link_test::tu2_encode_shared(orig);
    EXPECT_EQ(wire_tu1.view(), wire_tu2.view());

    auto from_tu2 = reflect_link_test::tu2_decode_shared(wire_tu1.view());
    ASSERT_TRUE(from_tu2.has_value());
    EXPECT_EQ(*from_tu2, orig);

    auto from_tu1 = base::from_json<reflect_link_test::SharedLinkRecord>(wire_tu2.view());
    ASSERT_TRUE(from_tu1.has_value());
    EXPECT_EQ(*from_tu1, orig);

    const base::Json dom_tu2 = reflect_link_test::tu2_encode_shared_dom(orig);
    auto dom_back = base::from_json_dom<reflect_link_test::SharedLinkRecord>(dom_tu2);
    ASSERT_TRUE(dom_back.has_value());
    EXPECT_EQ(*dom_back, orig);

    auto dom_back_tu2 = reflect_link_test::tu2_decode_shared_dom(base::to_json_dom(orig));
    ASSERT_TRUE(dom_back_tu2.has_value());
    EXPECT_EQ(*dom_back_tu2, orig);
}

TEST(JsonReflectTest, BaseContainersRoundTripTextAndDom) {
    jrt::BaseContainersDoc doc;
    doc.active = true;
    doc.tiny_s = -42;
    doc.tiny_u = 250;
    doc.count = -123456;
    doc.big = 18000000000000000000ULL;
    doc.ratio = 0.5f;
    doc.score = 98.75;
    doc.title = "engrave";
    doc.points.push_back(jrt::Point{1, 2});
    doc.points.push_back(jrt::Point{-3, 4});
    doc.nums.push_back(10);
    doc.nums.push_back(20);
    doc.nums.push_back(30);
    doc.pair_arr = {7, 8};
    doc.subtitle.emplace("v0.5.0");
    doc.patch_id = base::JsonNullable<base::i32>::of(55);
    base::JsonObject extra_obj;
    extra_obj.set("k", base::Json("v"));
    doc.extra = base::Json(base::move(extra_obj));
    doc.raw_payload = base::JsonRaw{base::String("[1,true,\"raw\"]")};
    doc.ordered_scores.push_back(base::String("z"), 1);
    doc.ordered_scores.push_back(base::String("a"), 2);
    doc.ordered_scores.push_back(base::String("m"), 3);

    const base::String text = base::to_json(doc);
    auto decoded = base::from_json<jrt::BaseContainersDoc>(text.view());
    ASSERT_TRUE(decoded.has_value()) << decoded.error().detail.c_str() << " at " << decoded.error().path.c_str();
    EXPECT_EQ(*decoded, doc);

    // Verify ordered KV map preserved exact insertion order.
    EXPECT_NE(text.view().find("\"ordered_scores\":{\"z\":1,\"a\":2,\"m\":3}"), base::StrView::npos);

    // DOM parity.
    const base::Json dom = base::to_json_dom(doc);
    auto from_dom = base::from_json_dom<jrt::BaseContainersDoc>(dom);
    ASSERT_TRUE(from_dom.has_value()) << from_dom.error().detail.c_str();
    EXPECT_EQ(*from_dom, doc);
    EXPECT_EQ(base::dump_json(dom).view(), text.view());
}

TEST(JsonReflectTest, StdContainersDuckTypingRoundTrip) {
    jrt::StdContainersDoc doc;
    doc.name = "std-duck";
    doc.values = {1, 2, 3, 4};
    doc.tag = "hello";
    doc.meta = {{"zeta", 9}, {"alpha", 1}, {"beta", 2}};

    const base::String wire = base::to_json(doc);
    EXPECT_EQ(wire.view(), "{\"name\":\"std-duck\",\"values\":[1,2,3,4],\"tag\":\"hello\",\"meta\":{\"zeta\":9,\"alpha\":1,\"beta\":2}}");

    auto parsed = base::from_json<jrt::StdContainersDoc>(wire.view());
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(*parsed, doc);

    const base::Json dom = base::to_json_dom(doc);
    auto parsed_dom = base::from_json_dom<jrt::StdContainersDoc>(dom);
    ASSERT_TRUE(parsed_dom.has_value());
    EXPECT_EQ(*parsed_dom, doc);

    // Absent std::optional and explicit null.
    auto absent_tag = base::from_json<jrt::StdContainersDoc>("{\"name\":\"x\",\"values\":[],\"meta\":{}}");
    ASSERT_TRUE(absent_tag.has_value());
    EXPECT_FALSE(absent_tag->tag.has_value());

    auto null_tag = base::from_json<jrt::StdContainersDoc>("{\"name\":\"x\",\"values\":[],\"tag\":null,\"meta\":{}}");
    ASSERT_TRUE(null_tag.has_value());
    EXPECT_FALSE(null_tag->tag.has_value());
}

TEST(JsonReflectTest, EmptyRecursiveAndNonAggregateStructs) {
    auto e_ok = base::from_json<jrt::EmptyStruct>("{}");
    ASSERT_TRUE(e_ok.has_value());
    EXPECT_EQ(base::to_json(jrt::EmptyStruct{}).view(), "{}");
    auto e_bad = base::from_json<jrt::EmptyStruct>("{\"a\":1}");
    ASSERT_FALSE(e_bad.has_value());
    EXPECT_EQ(e_bad.error().code, base::JsonErrorCode::UnknownKey);

    jrt::TreeNode root{base::String("root"), {}};
    root.children.push_back(jrt::TreeNode{base::String("c1"), {}});
    jrt::TreeNode c2{base::String("c2"), {}};
    c2.children.push_back(jrt::TreeNode{base::String("leaf"), {}});
    root.children.push_back(base::move(c2));

    const base::String tree_wire = base::to_json(root);
    auto tree_back = base::from_json<jrt::TreeNode>(tree_wire.view());
    ASSERT_TRUE(tree_back.has_value());
    EXPECT_EQ(*tree_back, root);

    // Non-aggregate private class using explicit json_fields.
    auto priv_def = base::from_json<jrt::PrivateRecord>("{\"id\":7}");
    ASSERT_TRUE(priv_def.has_value());
    EXPECT_EQ(priv_def->id(), 7);
    EXPECT_EQ(priv_def->label(), "default-label");
    EXPECT_EQ(base::to_json(*priv_def).view(), "{\"id\":7,\"label\":\"default-label\"}");

    auto priv_dom = base::from_json_dom<jrt::PrivateRecord>(base::to_json_dom(*priv_def));
    ASSERT_TRUE(priv_dom.has_value());
    EXPECT_EQ(*priv_dom, *priv_def);
}

TEST(JsonReflectTest, CamelCaseKeyOverrideDefaultSkipAndEmitNull) {
    jrt::CamelAndMods v;
    v.line_order = 3;
    v.default_ = true;
    v.class_ = "hero";
    v.renamed_field = 11;
    v.with_default = 42;
    v.skipped_cache = 777;

    const base::String wire = base::to_json(v);
    EXPECT_EQ(wire.view(), "{\"lineOrder\":3,\"default\":true,\"class\":\"hero\",\"wireName\":11,\"withDefault\":42,\"optNull\":null}");

    const base::Json dom = base::to_json_dom(v);
    EXPECT_EQ(base::dump_json(dom).view(), wire.view());

    // Decode omitting withDefault, optOmit, optNull -> with_default stays 42, optionals empty, skipped_cache stays 99.
    auto back = base::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9}");
    ASSERT_TRUE(back.has_value()) << back.error().detail.c_str() << " " << back.error().path.c_str();
    EXPECT_EQ(back->line_order, 5);
    EXPECT_FALSE(back->default_);
    EXPECT_EQ(back->class_.view(), "a");
    EXPECT_EQ(back->renamed_field, 9);
    EXPECT_EQ(back->with_default, 42);
    EXPECT_FALSE(back->opt_omit.has_value());
    EXPECT_FALSE(back->opt_null.has_value());
    EXPECT_EQ(back->skipped_cache, 99);

    // Passing skipped_cache on the wire must be rejected as UnknownKey.
    auto bad_skip =
        base::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9,\"skippedCache\":1}");
    ASSERT_FALSE(bad_skip.has_value());
    EXPECT_EQ(bad_skip.error().code, base::JsonErrorCode::UnknownKey);
    EXPECT_EQ(bad_skip.error().path.view(), "skippedCache");

    // Malformed present optional must error (not reset!).
    auto bad_opt =
        base::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9,\"optOmit\":\"nope\"}");
    ASSERT_FALSE(bad_opt.has_value());
    EXPECT_EQ(bad_opt.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_opt.error().path.view(), "optOmit");

    // Write-only StrView field.
    jrt::WriteOnlyViewDoc wo{"hello", 42};
    EXPECT_EQ(base::to_json(wo).view(), "{\"key\":\"hello\",\"val\":42}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(wo)).view(), "{\"key\":\"hello\",\"val\":42}");
}

TEST(JsonReflectTest, PoliciesMissingUnknownIgnoreDuplicateSortedEmitNullConstTag) {
    // missing = Keep, unknown = Skip.
    auto ks = base::from_json<jrt::PolicyKeepAndSkip>("{\"extra\":[1,2,3],\"a\":99}");
    ASSERT_TRUE(ks.has_value());
    EXPECT_EQ(ks->a, 99);
    EXPECT_EQ(ks->b, 25);

    auto ks_dom = base::from_json_dom<jrt::PolicyKeepAndSkip>(*base::parse_json("{\"extra\":true,\"b\":77}"));
    ASSERT_TRUE(ks_dom.has_value());
    EXPECT_EQ(ks_dom->a, 10);
    EXPECT_EQ(ks_dom->b, 77);

    // ignore = {"_c", "_x"}.
    auto ig_ok = base::from_json<jrt::PolicyIgnoreKeys>("{\"_c\":\"comment\",\"value\":7,\"_x\":{\"nested\":true}}");
    ASSERT_TRUE(ig_ok.has_value());
    EXPECT_EQ(ig_ok->value, 7);

    auto ig_bad = base::from_json<jrt::PolicyIgnoreKeys>("{\"value\":7,\"other\":1}");
    ASSERT_FALSE(ig_bad.has_value());
    EXPECT_EQ(ig_bad.error().code, base::JsonErrorCode::UnknownKey);
    EXPECT_EQ(ig_bad.error().path.view(), "other");
    EXPECT_EQ(ig_bad.error().offset, 12u);

    // duplicate = Error (default) vs LastWins.
    const base::StrView dup_input = "{\"x\":1,\"x\":2,\"y\":3}";
    auto dup_err = base::from_json<jrt::Point>(dup_input);
    ASSERT_FALSE(dup_err.has_value());
    EXPECT_EQ(dup_err.error().code, base::JsonErrorCode::DuplicateKey);
    EXPECT_EQ(dup_err.error().path.view(), "x");
    EXPECT_EQ(dup_err.error().offset, 8u);

    auto dup_ok = base::from_json<jrt::PolicyDupLastWins>("{\"x\":1,\"list\":[1,2],\"x\":9,\"list\":[3]}");
    ASSERT_TRUE(dup_ok.has_value());
    EXPECT_EQ(dup_ok->x, 9);
    ASSERT_EQ(dup_ok->list.size(), 1u);
    EXPECT_EQ(dup_ok->list[0], 3);

    // order = Sorted.
    jrt::PolicySorted ps{1, 2, 3};
    EXPECT_EQ(base::to_json(ps).view(), "{\"alpha\":2,\"middle\":3,\"zebra\":1}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(ps)).view(), "{\"alpha\":2,\"middle\":3,\"zebra\":1}");

    // emit_null_optionals = true.
    jrt::PolicyEmitNullAll en{};
    EXPECT_EQ(base::to_json(en).view(), "{\"a\":null,\"b\":null}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(en)).view(), "{\"a\":null,\"b\":null}");

    // const_tag.
    jrt::ConstTagEvent ev{120, base::String("cue")};
    const base::String ev_wire = base::to_json(ev);
    EXPECT_EQ(ev_wire.view(), "{\"type\":\"event\",\"tick\":120,\"label\":\"cue\"}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(ev)).view(), ev_wire.view());

    auto ev_ok = base::from_json<jrt::ConstTagEvent>(ev_wire.view());
    ASSERT_TRUE(ev_ok.has_value());
    EXPECT_EQ(*ev_ok, ev);

    auto ev_missing = base::from_json<jrt::ConstTagEvent>("{\"tick\":1,\"label\":\"a\"}");
    ASSERT_FALSE(ev_missing.has_value());
    EXPECT_EQ(ev_missing.error().code, base::JsonErrorCode::MissingKey);
    EXPECT_EQ(ev_missing.error().path.view(), "type");

    auto ev_wrong = base::from_json<jrt::ConstTagEvent>("{\"type\":\"other\",\"tick\":1,\"label\":\"a\"}");
    ASSERT_FALSE(ev_wrong.has_value());
    EXPECT_EQ(ev_wrong.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(ev_wrong.error().path.view(), "type");

    auto ev_wrong_dom = base::from_json_dom<jrt::ConstTagEvent>(*base::parse_json("{\"type\":\"other\",\"tick\":1,\"label\":\"a\"}"));
    ASSERT_FALSE(ev_wrong_dom.has_value());
    EXPECT_EQ(ev_wrong_dom.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(ev_wrong_dom.error().path.view(), "type");
}

TEST(JsonReflectTest, JsonNullableThreeStates) {
    struct Patch {
        base::JsonNullable<base::i32> a{};
        base::JsonNullable<base::String> b{};
        base::JsonNullable<base::i32> c{};
        bool operator==(const Patch &) const = default;
    };

    Patch p;
    p.a = base::JsonNullable<base::i32>::absent();
    p.b = base::JsonNullable<base::String>::null();
    p.c = base::JsonNullable<base::i32>::of(42);

    const base::String wire = base::to_json(p);
    EXPECT_EQ(wire.view(), "{\"b\":null,\"c\":42}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(p)).view(), wire.view());

    auto back = base::from_json<Patch>(wire.view());
    ASSERT_TRUE(back.has_value());
    EXPECT_TRUE(back->a.is_absent());
    EXPECT_TRUE(back->b.is_null());
    EXPECT_TRUE(back->c.has_value());
    EXPECT_EQ(*back->c.value, 42);
    EXPECT_EQ(*back, p);

    auto back_dom = base::from_json_dom<Patch>(base::to_json_dom(p));
    ASSERT_TRUE(back_dom.has_value());
    EXPECT_EQ(*back_dom, p);

    auto bad = base::from_json<Patch>("{\"c\":\"not-an-int\"}");
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad.error().path.view(), "c");
}

TEST(JsonReflectTest, StrictNumericsErrorPathsAndExactOffsets) {
    // Reject 1.0 and 1e2 for integers (both text and DOM).
    auto f_text = base::from_json<base::i32>("1.0");
    ASSERT_FALSE(f_text.has_value());
    EXPECT_EQ(f_text.error().code, base::JsonErrorCode::ExpectedInt);

    auto f_exp = base::from_json<base::i32>("1e2");
    ASSERT_FALSE(f_exp.has_value());
    EXPECT_EQ(f_exp.error().code, base::JsonErrorCode::ExpectedInt);

    auto f_dom = base::from_json_dom<base::i32>(base::Json(1.0));
    ASSERT_FALSE(f_dom.has_value());
    EXPECT_EQ(f_dom.error().code, base::JsonErrorCode::ExpectedInt);

    // Range checks on i8, u8, i32, u32, u64.
    EXPECT_FALSE(base::from_json<base::u8>("256").has_value());
    EXPECT_EQ(base::from_json<base::u8>("256").error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json<base::u8>("-1").error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json<base::i8>("128").error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json<base::i8>("-129").error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json<base::i32>("2147483648").error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json<base::i32>("-2147483649").error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json<base::f32>("1e300").error().code, base::JsonErrorCode::NumberOutOfRange);

    EXPECT_EQ(base::from_json_dom<base::u8>(base::Json(256)).error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json_dom<base::u8>(base::Json(-1)).error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(base::from_json_dom<base::i32>(base::Json(base::i64{2147483648LL})).error().code, base::JsonErrorCode::NumberOutOfRange);

    // Exact nested error path "items[2].count" + exact byte offset!
    const base::StrView nested_json = "{\"items\":[{\"count\":1},{\"count\":2},{\"count\":1.5}]}";
    const base::usize expected_offset = nested_json.find("1.5");
    auto bad_nested = base::from_json<jrt::OuterItems>(nested_json);
    ASSERT_FALSE(bad_nested.has_value());
    EXPECT_EQ(bad_nested.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_nested.error().path.view(), "items[2].count");
    EXPECT_EQ(bad_nested.error().offset, expected_offset);

    auto bad_nested_dom = base::from_json_dom<jrt::OuterItems>(*base::parse_json(nested_json));
    ASSERT_FALSE(bad_nested_dom.has_value());
    EXPECT_EQ(bad_nested_dom.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_nested_dom.error().path.view(), "items[2].count");

    // Fixed Array exact length checks.
    auto arr_ok = base::from_json<base::Array<base::i32, 3>>("[1,2,3]");
    ASSERT_TRUE(arr_ok.has_value());
    EXPECT_EQ((*arr_ok)[2], 3);

    auto arr_short = base::from_json<base::Array<base::i32, 3>>("[1,2]");
    ASSERT_FALSE(arr_short.has_value());
    EXPECT_EQ(arr_short.error().code, base::JsonErrorCode::ConstraintViolated);

    auto arr_long = base::from_json<base::Array<base::i32, 3>>("[1,2,3,4]");
    ASSERT_FALSE(arr_long.has_value());
    EXPECT_EQ(arr_long.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(arr_long.error().path.view(), "[3]");

    auto arr_dom_short = base::from_json_dom<base::Array<base::i32, 3>>(*base::parse_json("[1,2]"));
    ASSERT_FALSE(arr_dom_short.has_value());
    EXPECT_EQ(arr_dom_short.error().code, base::JsonErrorCode::ConstraintViolated);
}

TEST(JsonReflectTest, EnumStringAndInteger) {
    jrt::EnumHolder h{jrt::Color::Blue, jrt::NoteDur::Eighth};
    const base::String wire = base::to_json(h);
    EXPECT_EQ(wire.view(), "{\"color\":\"blue\",\"dur\":8}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(h)).view(), wire.view());

    auto back = base::from_json<jrt::EnumHolder>(wire.view());
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, h);

    auto back_dom = base::from_json_dom<jrt::EnumHolder>(base::to_json_dom(h));
    ASSERT_TRUE(back_dom.has_value());
    EXPECT_EQ(*back_dom, h);

    auto bad_str = base::from_json<jrt::EnumHolder>("{\"color\":\"purple\",\"dur\":4}");
    ASSERT_FALSE(bad_str.has_value());
    EXPECT_EQ(bad_str.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_str.error().path.view(), "color");

    auto bad_int = base::from_json<jrt::EnumHolder>("{\"color\":\"red\",\"dur\":3}");
    ASSERT_FALSE(bad_int.has_value());
    EXPECT_EQ(bad_int.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_int.error().path.view(), "dur");

    auto bad_dom_int = base::from_json_dom<jrt::EnumHolder>(*base::parse_json("{\"color\":\"red\",\"dur\":4.0}"));
    ASSERT_FALSE(bad_dom_int.has_value());
    EXPECT_EQ(bad_dom_int.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_dom_int.error().path.view(), "dur");
}

TEST(JsonReflectTest, TaggedVariantsAndUntaggedDefaultWithOuterOffset) {
    // Auto-injected tag (no const_tag on Cat/Dog).
    jrt::Pet cat = jrt::Cat{base::String("Mimi")};
    const base::String cat_wire = base::to_json(cat);
    EXPECT_EQ(cat_wire.view(), "{\"kind\":\"cat\",\"name\":\"Mimi\"}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(cat)).view(), cat_wire.view());

    auto cat_back = base::from_json<jrt::Pet>(cat_wire.view());
    ASSERT_TRUE(cat_back.has_value());
    EXPECT_EQ(cat_back->index(), 0u);
    EXPECT_EQ(std::get<jrt::Cat>(*cat_back).name.view(), "Mimi");

    auto dog_dom = base::from_json_dom<jrt::Pet>(*base::parse_json("{\"kind\":\"dog\",\"age\":6}"));
    ASSERT_TRUE(dog_dom.has_value());
    EXPECT_EQ(dog_dom->index(), 1u);
    EXPECT_EQ(std::get<jrt::Dog>(*dog_dom).age, 6);

    // Const-tag alternatives (no duplicate "type" key).
    jrt::ScoreEvent note = jrt::NoteEvent{64};
    EXPECT_EQ(base::to_json(note).view(), "{\"type\":\"note\",\"pitch\":64}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(note)).view(), "{\"type\":\"note\",\"pitch\":64}");
    auto note_back = base::from_json<jrt::ScoreEvent>("{\"type\":\"note\",\"pitch\":64}");
    ASSERT_TRUE(note_back.has_value());
    EXPECT_EQ(std::get<jrt::NoteEvent>(*note_back).pitch, 64);

    // Untagged default alternative: absent tag, null tag, and explicit tagged alt.
    jrt::OpEnvelope env;
    env.ops.push_back(jrt::SpecialOp{base::String("X")});
    env.ops.push_back(jrt::PlainOp{5});
    const base::String env_wire = base::to_json(env);
    EXPECT_EQ(env_wire.view(), "{\"ops\":[{\"type\":\"special\",\"code\":\"X\"},{\"count\":5}]}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(env)).view(), env_wire.view());

    auto env_back = base::from_json<jrt::OpEnvelope>(env_wire.view());
    ASSERT_TRUE(env_back.has_value());
    EXPECT_EQ(*env_back, env);

    // Explicit null tag also routes to untagged_index (PlainOp).
    auto env_null_tag = base::from_json<jrt::OpEnvelope>("{\"ops\":[{\"type\":null,\"count\":9}]}");
    ASSERT_TRUE(env_null_tag.has_value());
    ASSERT_EQ(env_null_tag->ops.size(), 1u);
    EXPECT_EQ(env_null_tag->ops[0].index(), 1u);
    EXPECT_EQ(std::get<jrt::PlainOp>(env_null_tag->ops[0]).count, 9);

    auto env_null_dom = base::from_json_dom<jrt::OpEnvelope>(*base::parse_json("{\"ops\":[{\"type\":null,\"count\":9}]}"));
    ASSERT_TRUE(env_null_dom.has_value());
    EXPECT_EQ(std::get<jrt::PlainOp>(env_null_dom->ops[0]).count, 9);

    // Inner error inside tagged variant must report outer byte offset + full path!
    const base::StrView bad_env_wire = "{\"ops\":[{\"type\":\"special\",\"code\":\"ok\"},{\"count\":\"bad\"}]}";
    const base::usize bad_offset = bad_env_wire.find("\"bad\"");
    auto bad_env = base::from_json<jrt::OpEnvelope>(bad_env_wire);
    ASSERT_FALSE(bad_env.has_value());
    EXPECT_EQ(bad_env.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_env.error().path.view(), "ops[1].count");
    EXPECT_EQ(bad_env.error().offset, bad_offset);

    // Unknown tag fails cleanly.
    auto bad_tag = base::from_json<jrt::Pet>("{\"kind\":\"bird\",\"name\":\"Tweety\"}");
    ASSERT_FALSE(bad_tag.has_value());
    EXPECT_EQ(bad_tag.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_tag.error().path.view(), "kind");

    // 3-arg json_tag with non-empty default tag: absent, null, or "a" all decode to DefaultAltA; to_json emits "type":"a".
    auto def_absent = base::from_json<jrt::DefaultTaggedUnion>("{\"name\":\"x\"}");
    ASSERT_TRUE(def_absent.has_value());
    EXPECT_EQ(def_absent->index(), 0u);
    EXPECT_EQ(std::get<jrt::DefaultAltA>(*def_absent).name.view(), "x");
    EXPECT_EQ(base::to_json(*def_absent).view(), "{\"type\":\"a\",\"name\":\"x\"}");

    auto def_null = base::from_json<jrt::DefaultTaggedUnion>("{\"type\":null,\"name\":\"y\"}");
    ASSERT_TRUE(def_null.has_value());
    EXPECT_EQ(std::get<jrt::DefaultAltA>(*def_null).name.view(), "y");

    auto def_explicit = base::from_json<jrt::DefaultTaggedUnion>("{\"type\":\"a\",\"name\":\"z\"}");
    ASSERT_TRUE(def_explicit.has_value());
    EXPECT_EQ(std::get<jrt::DefaultAltA>(*def_explicit).name.view(), "z");

    // 3-arg json_tag with tags.size() == N - 1 and default_idx == N - 1.
    auto short_def = base::from_json<jrt::ShortTagUnion>("{\"val\":12}");
    ASSERT_TRUE(short_def.has_value());
    EXPECT_EQ(short_def->index(), 1u);
    EXPECT_EQ(std::get<jrt::ShortAltB>(*short_def).val, 12);
    EXPECT_EQ(base::to_json(*short_def).view(), "{\"val\":12}");
}

TEST(JsonReflectTest, UntaggedByKindVariantsTextAndDom) {
    // variant<String, i32>
    jrt::StrOrInt s_val = base::String("hello");
    jrt::StrOrInt i_val = base::i32{42};
    EXPECT_EQ(base::to_json(s_val).view(), "\"hello\"");
    EXPECT_EQ(base::to_json(i_val).view(), "42");

    auto s_back = base::from_json<jrt::StrOrInt>("\"hello\"");
    ASSERT_TRUE(s_back.has_value());
    EXPECT_EQ(s_back->index(), 0u);
    EXPECT_EQ(std::get<base::String>(*s_back).view(), "hello");

    auto i_back = base::from_json<jrt::StrOrInt>("42");
    ASSERT_TRUE(i_back.has_value());
    EXPECT_EQ(i_back->index(), 1u);
    EXPECT_EQ(std::get<base::i32>(*i_back), 42);

    auto bad_kind = base::from_json<jrt::StrOrInt>("true");
    ASSERT_FALSE(bad_kind.has_value());
    EXPECT_EQ(bad_kind.error().code, base::JsonErrorCode::ConstraintViolated);

    // MultiKind: bool / i32 / f64 / String / Vec<i32> / Point.
    const base::Json d_int = base::to_json_dom(jrt::MultiKind{base::i32{7}});
    EXPECT_TRUE(d_int.is_int());
    auto d_int_back = base::from_json_dom<jrt::MultiKind>(d_int);
    ASSERT_TRUE(d_int_back.has_value());
    EXPECT_EQ(d_int_back->index(), 1u);
    EXPECT_EQ(std::get<base::i32>(*d_int_back), 7);

    // f64(2.0) preserves JsonKind::Double in DOM and decodes back to f64!
    const base::Json d_dbl = base::to_json_dom(jrt::MultiKind{base::f64{2.0}});
    EXPECT_TRUE(d_dbl.is_double());
    auto d_dbl_back = base::from_json_dom<jrt::MultiKind>(d_dbl);
    ASSERT_TRUE(d_dbl_back.has_value());
    EXPECT_EQ(d_dbl_back->index(), 2u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*d_dbl_back), 2.0);

    auto t_dbl = base::from_json<jrt::MultiKind>("2.5");
    ASSERT_TRUE(t_dbl.has_value());
    EXPECT_EQ(t_dbl->index(), 2u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*t_dbl), 2.5);

    auto t_arr = base::from_json<jrt::MultiKind>("[1,2]");
    ASSERT_TRUE(t_arr.has_value());
    EXPECT_EQ(t_arr->index(), 4u);

    auto t_obj = base::from_json<jrt::MultiKind>("{\"x\":3,\"y\":4}");
    ASSERT_TRUE(t_obj.has_value());
    EXPECT_EQ(t_obj->index(), 5u);
    EXPECT_EQ(std::get<jrt::Point>(*t_obj), (jrt::Point{3, 4}));

    // variant<String, f64> (no int alt): integer token 42 decodes into f64 on both text and DOM.
    auto sd_text = base::from_json<jrt::StrOrDouble>("42");
    ASSERT_TRUE(sd_text.has_value());
    EXPECT_EQ(sd_text->index(), 1u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*sd_text), 42.0);

    auto sd_dom = base::from_json_dom<jrt::StrOrDouble>(base::Json(42));
    ASSERT_TRUE(sd_dom.has_value());
    EXPECT_EQ(sd_dom->index(), 1u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*sd_dom), 42.0);
}

TEST(JsonReflectTest, KvMapModifierAndCustomCodec) {
    jrt::KvMapHolder kv;
    kv.base_map.push_back({base::String("second"), 2});
    kv.base_map.push_back({base::String("first"), 1});
    kv.std_map.push_back({"b", 20});
    kv.std_map.push_back({"a", 10});

    const base::String wire = base::to_json(kv);
    EXPECT_EQ(wire.view(), "{\"base_map\":{\"second\":2,\"first\":1},\"std_map\":{\"b\":20,\"a\":10}}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(kv)).view(), wire.view());

    auto back = base::from_json<jrt::KvMapHolder>(wire.view());
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, kv);

    auto bad_kv = base::from_json<jrt::KvMapHolder>("{\"base_map\":{\"ok\":1,\"bad\":\"nope\"},\"std_map\":{}}");
    ASSERT_FALSE(bad_kv.has_value());
    EXPECT_EQ(bad_kv.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_kv.error().path.view(), "base_map.bad");

    // Custom JsonCodec<Fraction>.
    jrt::Meter meter{jrt::Fraction{3, 4}};
    EXPECT_EQ(base::to_json(meter).view(), "{\"signature\":\"3/4\"}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(meter)).view(), "{\"signature\":\"3/4\"}");

    auto meter_back = base::from_json<jrt::Meter>("{\"signature\":\"6/8\"}");
    ASSERT_TRUE(meter_back.has_value());
    EXPECT_EQ(meter_back->signature, (jrt::Fraction{6, 8}));

    auto meter_dom = base::from_json_dom<jrt::Meter>(*base::parse_json("{\"signature\":\"5/4\"}"));
    ASSERT_TRUE(meter_dom.has_value());
    EXPECT_EQ(meter_dom->signature, (jrt::Fraction{5, 4}));

    auto meter_bad = base::from_json<jrt::Meter>("{\"signature\":\"3/0\"}");
    ASSERT_FALSE(meter_bad.has_value());
    EXPECT_EQ(meter_bad.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(meter_bad.error().path.view(), "signature");
}

TEST(JsonReflectTest, ConstraintsAndValidateHook) {
    // "caf\xC3\xA9" = 5 UTF-8 bytes, 4 Unicode codepoints (passes max_chars(4)).
    // "\xF0\x9F\x8E\xB5\xF0\x9F\x8E\xB6" = 8 UTF-8 bytes, 2 codepoints (passes max_chars(2)).
    const base::StrView valid_json = "{\"min_val\":2,\"max_val\":10,\"level\":10,\"gain\":-12.5,"
                                     "\"title\":\"caf\xC3\xA9\",\"tags\":[1],\"code\":\"EN-42\",\"even_num\":8,"
                                     "\"opt_percent\":100,\"opt_note\":\"\xF0\x9F\x8E\xB5\xF0\x9F\x8E\xB6\"}";

    auto ok = base::from_json<jrt::ConstrainedConfig>(valid_json);
    ASSERT_TRUE(ok.has_value()) << ok.error().detail.c_str() << " at " << ok.error().path.c_str();
    EXPECT_EQ(ok->level, 10);
    EXPECT_EQ(ok->title.view(), "caf\xC3\xA9");

    auto ok_dom = base::from_json_dom<jrt::ConstrainedConfig>(*base::parse_json(valid_json));
    ASSERT_TRUE(ok_dom.has_value());
    EXPECT_EQ(*ok_dom, *ok);

    // Null/absent optionals & JsonNullable bypass inner range/non_empty/max_chars constraints.
    const base::StrView null_opts =
        "{\"min_val\":1,\"max_val\":1,\"level\":1,\"gain\":0.0,"
        "\"title\":\"ok\",\"tags\":[9],\"code\":\"EN-0\",\"even_num\":0,\"opt_percent\":null,\"nullable_rank\":null}";
    EXPECT_TRUE(base::from_json<jrt::ConstrainedConfig>(null_opts).has_value());

    // JsonNullable engaged out of range fails constraint.
    auto bad_nullable = base::from_json<jrt::ConstrainedConfig>("{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\","
                                                                "\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2,\"nullable_rank\":9}");
    ASSERT_FALSE(bad_nullable.has_value());
    EXPECT_EQ(bad_nullable.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_nullable.error().path.view(), "nullable_rank");

    // json_range failure (unsigned).
    auto bad_level = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":11,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_level.has_value());
    EXPECT_EQ(bad_level.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_level.error().path.view(), "level");

    // json_range failure (optional engaged out of range).
    auto bad_opt_pct = base::from_json<jrt::ConstrainedConfig>("{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\","
                                                               "\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2,\"opt_percent\":101}");
    ASSERT_FALSE(bad_opt_pct.has_value());
    EXPECT_EQ(bad_opt_pct.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_opt_pct.error().path.view(), "opt_percent");

    // json_max_chars UTF-8 codepoint failure (5 codepoints > 4).
    auto bad_chars = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"caf\xC3\xA9!\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_chars.has_value());
    EXPECT_EQ(bad_chars.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_chars.error().path.view(), "title");

    // json_non_empty failure on sequence.
    auto bad_empty = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[],\"code\":\"EN-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_empty.has_value());
    EXPECT_EQ(bad_empty.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_empty.error().path.view(), "tags");

    // json_check StrView-returning lambda (verifies custom error detail).
    auto bad_code = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"XX-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_code.has_value());
    EXPECT_EQ(bad_code.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_code.error().path.view(), "code");
    EXPECT_EQ(bad_code.error().detail.view(), "code must start with EN-");

    // json_check bool-returning lambda.
    auto bad_even = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":3}");
    ASSERT_FALSE(bad_even.has_value());
    EXPECT_EQ(bad_even.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_even.error().path.view(), "even_num");

    // Cross-field JsonMeta<T>::validate hook (text + DOM).
    const base::StrView bad_cross =
        "{\"min_val\":20,\"max_val\":10,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}";
    auto cross_text = base::from_json<jrt::ConstrainedConfig>(bad_cross);
    ASSERT_FALSE(cross_text.has_value());
    EXPECT_EQ(cross_text.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(cross_text.error().detail.view(), "min_val must be <= max_val");

    auto cross_dom = base::from_json_dom<jrt::ConstrainedConfig>(*base::parse_json(bad_cross));
    ASSERT_FALSE(cross_dom.has_value());
    EXPECT_EQ(cross_dom.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(cross_dom.error().detail.view(), "min_val must be <= max_val");
}

} // namespace
