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

struct BitFieldStruct {
    int a : 3 = 0;
    int b : 5 = 0;
};

struct RefMemberStruct {
    int &r;
};

struct DefaultRefMemberStruct {
    static inline int global_x = 0;
    int &r = global_x;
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

struct MergeProbeInner {
    base::Optional<base::i32> first{};
    base::Optional<base::i32> second{};

    bool operator==(const MergeProbeInner &) const = default;
};

struct PolicyDupLastWins {
    base::i32 x = 0;
    base::Vec<base::i32> list{};
    MergeProbeInner nested{};
    base::Vec<base::Pair<base::String, base::i32>> kv{};

    bool operator==(const PolicyDupLastWins &) const = default;
};

struct PolicySorted {
    base::i32 zebra = 1;
    base::i32 alpha = 2;
    base::i32 middle = 3;

    bool operator==(const PolicySorted &) const = default;
};

struct PolicyUnsorted {
    base::i32 zebra = 1;
    base::i32 alpha = 2;
    base::i32 middle = 3;

    bool operator==(const PolicyUnsorted &) const = default;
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
    base::Span<const base::i32> vals{};
    base::i32 tail = 0;
};

struct ItemCount {
    base::i32 count = 0;
    bool operator==(const ItemCount &) const = default;
};

struct OuterItems {
    base::Vec<ItemCount> items{};
    bool operator==(const OuterItems &) const = default;
};

enum class Color : base::u8 { Red, Green, Blue };

enum class NoteDur : base::i32 { Whole = 1, Half = 2, Quarter = 4, Eighth = 8 };

enum class BigMask : base::u64 { Zero = 0, AllBits = ~base::u64{0} };

struct EnumHolder {
    Color color = Color::Red;
    NoteDur dur = NoteDur::Quarter;
    BigMask mask = BigMask::Zero;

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

struct LastWinsCat {
    base::String name{};
    bool operator==(const LastWinsCat &) const = default;
};

struct LastWinsDog {
    base::i32 age = 0;
    bool operator==(const LastWinsDog &) const = default;
};

using LastWinsPet = std::variant<LastWinsCat, LastWinsDog>;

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

struct LastWinsNoteEvent {
    base::i32 pitch = 60;
    bool operator==(const LastWinsNoteEvent &) const = default;
};

struct LastWinsRestEvent {
    base::i32 duration = 4;
    bool operator==(const LastWinsRestEvent &) const = default;
};

using LastWinsScoreEvent = std::variant<LastWinsNoteEvent, LastWinsRestEvent>;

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

// Custom JsonCodec leaf types.
struct Fraction {
    base::i32 num = 0;
    base::i32 den = 1;

    bool operator==(const Fraction &) const = default;
};

struct Meter {
    Fraction signature{};
    bool operator==(const Meter &) const = default;
};

// Decode-only codecs exercising symmetric read <-> read_dom fallback without write.
struct TextOnlyLeaf {
    base::i32 v = 0;
    bool operator==(const TextOnlyLeaf &) const = default;
};

struct DomOnlyLeaf {
    base::i32 v = 0;
    bool operator==(const DomOnlyLeaf &) const = default;
};

struct DecodeOnlyEnvelope {
    TextOnlyLeaf from_text{};
    DomOnlyLeaf from_dom{};

    bool operator==(const DecodeOnlyEnvelope &) const = default;
};

// Untagged by_kind variants.
using StrOrInt = std::variant<base::String, base::i32>;
using StrOrDouble = std::variant<base::String, base::f64>;
using FractionOrInt = std::variant<Fraction, base::i32>;
using MultiKind = std::variant<bool, base::f64, base::String, base::Vec<base::i32>, Point>;

// KV-map fields via json_kv_map modifier (direct, Optional, and JsonNullable).
struct KvMapHolder {
    base::Vec<base::Pair<base::String, base::i32>> base_map{};
    std::vector<std::pair<std::string, base::i32>> std_map{};
    std::optional<std::vector<std::pair<std::string, base::i32>>> opt_std_map{};
    base::JsonNullable<base::Vec<base::Pair<base::String, base::i32>>> nullable_base_map{};

    bool operator==(const KvMapHolder &) const = default;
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

struct StrictNullDoc {
    base::Optional<bool> flag{};
    base::Optional<base::i32> count{};
    base::Optional<base::i64> big{};
    base::Optional<base::u32> ucount{};
    base::Optional<base::u64> ubig{};
    base::Optional<base::f32> ratio_f32{};
    base::Optional<base::f64> ratio{};
    base::Optional<base::String> label{};
    base::Optional<Point> pt{};
    base::Optional<base::Vec<base::i32>> nums{};
    base::Optional<Fraction> frac{};
    std::optional<std::string> std_label{};
    std::optional<int> std_num{};
    base::Optional<base::Vec<base::Pair<base::String, base::i32>>> kv{};
    base::Optional<base::Json> j{};
    base::Optional<base::JsonRaw> raw{};
    base::JsonNullable<base::i32> nullable_val{};
    base::JsonNullable<base::Json> nullable_json{};

    bool operator==(const StrictNullDoc &) const = default;
};

struct StrictNullParent {
    base::Optional<StrictNullDoc> child{};

    bool operator==(const StrictNullParent &) const = default;
};

struct PerFieldNullDoc {
    base::Optional<base::i32> strict_i32{};
    base::Optional<base::i32> loose_i32{};
    base::Optional<base::String> strict_str{};
    base::Optional<bool> strict_bool{};
    base::Optional<base::Vec<base::i32>> strict_vec{};
    base::Optional<Point> strict_pt{};
    base::Optional<Fraction> strict_frac{};
    std::optional<int> strict_std_opt{};
    base::Optional<base::i32> strict_ranged{};
    base::Optional<base::Json> strict_json{};
    base::JsonNullable<base::String> nullable_str{};

    bool operator==(const PerFieldNullDoc &) const = default;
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
    static constexpr auto fields = base::json_fields(base::json_field(&jrt::PolicyDupLastWins::nested, base::json_default),
                                                     base::json_field(&jrt::PolicyDupLastWins::kv, base::json_default, base::json_kv_map));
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
struct JsonEnum<jrt::BigMask> {
    static constexpr auto table = base::Array{
        base::Pair{base::u64(0), jrt::BigMask::Zero},
        base::Pair{~base::u64{0}, jrt::BigMask::AllBits},
    };
};

template <>
struct JsonMeta<jrt::Pet> {
    static constexpr auto tag = base::json_tag("kind", base::Array<base::StrView, 2>{"cat", "dog"});
};

template <>
struct JsonMeta<jrt::LastWinsPet> {
    static constexpr auto tag = base::json_tag("kind", base::Array<base::StrView, 2>{"cat", "dog"});
    static constexpr auto duplicate = base::JsonDuplicatePolicy::LastWins;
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
struct JsonMeta<jrt::LastWinsNoteEvent> {
    static constexpr auto const_tag = base::Pair<base::StrView, base::StrView>{"type", "note"};
};

template <>
struct JsonMeta<jrt::LastWinsRestEvent> {
    static constexpr auto const_tag = base::Pair<base::StrView, base::StrView>{"type", "rest"};
};

template <>
struct JsonMeta<jrt::LastWinsScoreEvent> {
    static constexpr auto tag = base::json_tag("type", base::Array<base::StrView, 2>{"note", "rest"});
    static constexpr auto duplicate = base::JsonDuplicatePolicy::LastWins;
};

template <>
struct JsonMeta<jrt::AnyOp> {
    static constexpr auto tag = base::json_tag("type", base::Array<base::StrView, 2>{"special", ""}, base::usize(1));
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
struct JsonMeta<jrt::FractionOrInt> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::MultiKind> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::KvMapHolder> {
    static constexpr auto fields = base::json_fields(base::json_field(&jrt::KvMapHolder::base_map, base::json_kv_map),
                                                     base::json_field(&jrt::KvMapHolder::std_map, base::json_kv_map),
                                                     base::json_field(&jrt::KvMapHolder::opt_std_map, base::json_kv_map),
                                                     base::json_field(&jrt::KvMapHolder::nullable_base_map, base::json_kv_map));
};

template <>
struct JsonCodec<jrt::Fraction> {
    static constexpr auto json_kind_mask = base::JsonKindMask::String;

    static bool parse_str(base::StrView sv, jrt::Fraction &out, base::usize err_offset, base::JsonDecodeError &err) {
        const base::Optional<base::usize> slash = sv.find('/');
        if (!slash.has_value() || *slash == 0 || *slash + 1 >= sv.size()) {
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
        if (!parse_i32(sv.substr(0, *slash), n) || !parse_i32(sv.substr(*slash + 1), d)) {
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
struct JsonCodec<jrt::TextOnlyLeaf> {
    static bool read(base::JsonReader &r, jrt::TextOnlyLeaf &out, base::JsonDecodeError &) {
        base::i32 n = 0;
        if (!r.read_int(n)) return false;
        out.v = n * 10;
        return true;
    }
};

template <>
struct JsonCodec<jrt::DomOnlyLeaf> {
    static bool read_dom(base::JsonRef ref, jrt::DomOnlyLeaf &out, base::JsonDecodeError &err) {
        const auto n = ref.try_int<base::i32>();
        if (!n) {
            err.code = base::JsonErrorCode::ExpectedInt;
            err.detail.assign("expected int for DomOnlyLeaf");
            return false;
        }
        out.v = *n + 100;
        return true;
    }
};

template <>
struct JsonMeta<jrt::ConstrainedConfig> {
    static constexpr auto fields = base::json_fields(
        base::json_field(&jrt::ConstrainedConfig::level, base::json_range(1, 10)),
        base::json_field(&jrt::ConstrainedConfig::gain, base::json_range(-12.5, 12.5)),
        base::json_field(&jrt::ConstrainedConfig::title, base::json_non_empty, base::json_max_chars(4)),
        base::json_field(&jrt::ConstrainedConfig::tags, base::json_non_empty),
        base::json_field(&jrt::ConstrainedConfig::code, base::json_check([](const base::String &s) -> base::String {
            if (s.starts_with("EN-")) return base::String{};
            // Intentionally > 23 bytes to exercise heap-allocated temporary return value lifetime.
            return base::format("code '{}' must start with EN- prefix (heap-allocated diagnostic)", s.view());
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

template <>
struct JsonMeta<jrt::StrictNullDoc> {
    static constexpr auto null_policy = base::JsonNullPolicy::Reject;
    static constexpr auto fields = base::json_fields(base::json_field(&jrt::StrictNullDoc::kv, base::json_kv_map));
};

template <>
struct JsonMeta<jrt::StrictNullParent> {
    static constexpr auto null_policy = base::JsonNullPolicy::Reject;
};

template <>
struct JsonMeta<jrt::PerFieldNullDoc> {
    static constexpr auto fields =
        base::json_fields(base::json_field(&jrt::PerFieldNullDoc::strict_i32, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_str, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_bool, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_vec, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_pt, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_frac, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_std_opt, base::json_reject_null),
                          base::json_field(&jrt::PerFieldNullDoc::strict_ranged, base::json_reject_null, base::json_range(1, 10)),
                          base::json_field(&jrt::PerFieldNullDoc::strict_json, base::json_reject_null));
};

} // namespace base

namespace {

// Static reflection checks (including negative checks for bit-fields and reference members).
static_assert(base::reflect::ReflectableAggregate<jrt::EmptyStruct>);
static_assert(base::reflect::ConstexprExemplar<jrt::EmptyStruct>);
static_assert(base::reflect::field_count<jrt::EmptyStruct> == 0);
static_assert(base::reflect::field_names<jrt::EmptyStruct>().empty());

static_assert(!base::reflect::ConstexprExemplar<jrt::NonConstexprAgg>);
static_assert(!base::reflect::ReflectableAggregate<jrt::BitFieldStruct>);
static_assert(!base::reflect::ConstexprExemplar<jrt::BitFieldStruct>);
static_assert(!base::reflect::ReflectableAggregate<jrt::RefMemberStruct>);
static_assert(!base::reflect::ConstexprExemplar<jrt::RefMemberStruct>);
static_assert(!base::reflect::ReflectableAggregate<jrt::DefaultRefMemberStruct>);
static_assert(!base::reflect::ConstexprExemplar<jrt::DefaultRefMemberStruct>);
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

// by_kind disjointness checks: int and double share JSON Number kind -> rejected!
static_assert(!base::detail::verify_by_kind_disjoint<std::variant<base::i32, base::f64>>());
static_assert(base::detail::verify_by_kind_disjoint<jrt::StrOrInt>());
static_assert(base::detail::verify_by_kind_disjoint<jrt::StrOrDouble>());
static_assert(base::detail::verify_by_kind_disjoint<jrt::FractionOrInt>());
static_assert(base::detail::verify_by_kind_disjoint<jrt::MultiKind>());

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

    const base::Json dom_tu1 = base::to_json_dom(orig);
    auto dom_back_tu2 = reflect_link_test::tu2_decode_shared_dom(dom_tu1);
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
    EXPECT_TRUE(text.view().find("\"ordered_scores\":{\"z\":1,\"a\":2,\"m\":3}").has_value());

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

TEST(JsonReflectTest, CamelCaseKeyOverrideDefaultSkipEmitNullAndWriteOnlySpan) {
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

    auto bad_skip =
        base::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9,\"skippedCache\":1}");
    ASSERT_FALSE(bad_skip.has_value());
    EXPECT_EQ(bad_skip.error().code, base::JsonErrorCode::UnknownKey);
    EXPECT_EQ(bad_skip.error().path.view(), "skippedCache");

    auto bad_opt =
        base::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9,\"optOmit\":\"nope\"}");
    ASSERT_FALSE(bad_opt.has_value());
    EXPECT_EQ(bad_opt.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_opt.error().path.view(), "optOmit");

    // Write-only StrView and Span<const i32> fields.
    const base::i32 raw_nums[3] = {10, 20, 30};
    jrt::WriteOnlyViewDoc wo{"hello", base::Span<const base::i32>(raw_nums, 3), 42};
    EXPECT_EQ(base::to_json(wo).view(), "{\"key\":\"hello\",\"vals\":[10,20,30],\"tail\":42}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(wo)).view(), "{\"key\":\"hello\",\"vals\":[10,20,30],\"tail\":42}");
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

    // duplicate = Error (default) vs LastWins (including fresh nested struct replacement + LastWins KV map).
    const base::StrView dup_input = "{\"x\":1,\"x\":2,\"y\":3}";
    auto dup_err = base::from_json<jrt::Point>(dup_input);
    ASSERT_FALSE(dup_err.has_value());
    EXPECT_EQ(dup_err.error().code, base::JsonErrorCode::DuplicateKey);
    EXPECT_EQ(dup_err.error().path.view(), "x");
    EXPECT_EQ(dup_err.error().offset, 8u);

    auto dup_ok = base::from_json<jrt::PolicyDupLastWins>(
        "{\"x\":1,\"list\":[1,2],\"nested\":{\"first\":10},\"nested\":{\"second\":20},\"x\":9,\"list\":[3],\"kv\":{\"a\":1,\"a\":2}}");
    ASSERT_TRUE(dup_ok.has_value());
    EXPECT_EQ(dup_ok->x, 9);
    ASSERT_EQ(dup_ok->list.size(), 1u);
    EXPECT_EQ(dup_ok->list[0], 3);
    // Fresh local tmp ensures second nested object replaces (does not merge) first!
    EXPECT_FALSE(dup_ok->nested.first.has_value());
    ASSERT_TRUE(dup_ok->nested.second.has_value());
    EXPECT_EQ(*dup_ok->nested.second, 20);
    ASSERT_EQ(dup_ok->kv.size(), 1u);
    EXPECT_EQ(dup_ok->kv[0].first.view(), "a");
    EXPECT_EQ(dup_ok->kv[0].second, 2);

    // order = Sorted, and JsonWriteOptions{.sort_keys = true} on unsorted struct.
    jrt::PolicySorted ps{1, 2, 3};
    EXPECT_EQ(base::to_json(ps).view(), "{\"alpha\":2,\"middle\":3,\"zebra\":1}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(ps)).view(), "{\"alpha\":2,\"middle\":3,\"zebra\":1}");

    jrt::PolicyUnsorted pu{1, 2, 3};
    EXPECT_EQ(base::to_json(pu).view(), "{\"zebra\":1,\"alpha\":2,\"middle\":3}");
    EXPECT_EQ(base::to_json(pu, {.sort_keys = true}).view(), "{\"alpha\":2,\"middle\":3,\"zebra\":1}");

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

TEST(JsonReflectTest, JsonNullableThreeStatesAndEncapsulation) {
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

    EXPECT_EQ(p.a.state(), base::JsonNullable<base::i32>::State::Absent);
    EXPECT_EQ(p.a.try_value(), nullptr);
    EXPECT_EQ(p.b.state(), base::JsonNullable<base::String>::State::Null);
    EXPECT_EQ(p.b.try_value(), nullptr);
    ASSERT_NE(p.c.try_value(), nullptr);
    EXPECT_EQ(*p.c.try_value(), 42);

    const base::String wire = base::to_json(p);
    EXPECT_EQ(wire.view(), "{\"b\":null,\"c\":42}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(p)).view(), wire.view());

    auto back = base::from_json<Patch>(wire.view());
    ASSERT_TRUE(back.has_value());
    EXPECT_TRUE(back->a.is_absent());
    EXPECT_TRUE(back->b.is_null());
    EXPECT_TRUE(back->c.has_value());
    EXPECT_EQ(back->c.value(), 42);
    EXPECT_EQ(*back, p);

    back->c.set_null();
    EXPECT_TRUE(back->c.is_null());
    EXPECT_EQ(back->c.try_value(), nullptr);
    back->c.emplace(99);
    EXPECT_TRUE(back->c.has_value());
    EXPECT_EQ(back->c.value(), 99);
    back->c.reset();
    EXPECT_TRUE(back->c.is_absent());

    auto back_dom = base::from_json_dom<Patch>(base::to_json_dom(p));
    ASSERT_TRUE(back_dom.has_value());
    EXPECT_EQ(*back_dom, p);

    auto bad = base::from_json<Patch>("{\"c\":\"not-an-int\"}");
    ASSERT_FALSE(bad.has_value());
    EXPECT_EQ(bad.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad.error().path.view(), "c");
}

TEST(JsonReflectTest, StrictNumericsErrorPathsAndExactOffsets) {
    auto f_text = base::from_json<base::i32>("1.0");
    ASSERT_FALSE(f_text.has_value());
    EXPECT_EQ(f_text.error().code, base::JsonErrorCode::ExpectedInt);

    auto f_exp = base::from_json<base::i32>("1e2");
    ASSERT_FALSE(f_exp.has_value());
    EXPECT_EQ(f_exp.error().code, base::JsonErrorCode::ExpectedInt);

    auto f_dom = base::from_json_dom<base::i32>(base::Json(1.0));
    ASSERT_FALSE(f_dom.has_value());
    EXPECT_EQ(f_dom.error().code, base::JsonErrorCode::ExpectedInt);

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

    const base::StrView nested_json = "{\"items\":[{\"count\":1},{\"count\":2},{\"count\":1.5}]}";
    const base::usize expected_offset = *nested_json.find("1.5");
    auto bad_nested = base::from_json<jrt::OuterItems>(nested_json);
    ASSERT_FALSE(bad_nested.has_value());
    EXPECT_EQ(bad_nested.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_nested.error().path.view(), "items[2].count");
    EXPECT_EQ(bad_nested.error().offset, expected_offset);

    auto bad_nested_dom = base::from_json_dom<jrt::OuterItems>(*base::parse_json(nested_json));
    ASSERT_FALSE(bad_nested_dom.has_value());
    EXPECT_EQ(bad_nested_dom.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_nested_dom.error().path.view(), "items[2].count");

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

TEST(JsonReflectTest, EnumStringSignedAndUnsignedU64Max) {
    jrt::EnumHolder h{jrt::Color::Blue, jrt::NoteDur::Eighth, jrt::BigMask::AllBits};
    const base::String wire = base::to_json(h);
    EXPECT_EQ(wire.view(), "{\"color\":\"blue\",\"dur\":8,\"mask\":18446744073709551615}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(h)).view(), wire.view());

    auto back = base::from_json<jrt::EnumHolder>(wire.view());
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, h);

    auto back_dom = base::from_json_dom<jrt::EnumHolder>(base::to_json_dom(h));
    ASSERT_TRUE(back_dom.has_value());
    EXPECT_EQ(*back_dom, h);

    auto bad_str = base::from_json<jrt::EnumHolder>("{\"color\":\"purple\",\"dur\":4,\"mask\":0}");
    ASSERT_FALSE(bad_str.has_value());
    EXPECT_EQ(bad_str.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_str.error().path.view(), "color");

    auto bad_int = base::from_json<jrt::EnumHolder>("{\"color\":\"red\",\"dur\":3,\"mask\":0}");
    ASSERT_FALSE(bad_int.has_value());
    EXPECT_EQ(bad_int.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_int.error().path.view(), "dur");

    auto bad_u64 = base::from_json<jrt::EnumHolder>("{\"color\":\"red\",\"dur\":4,\"mask\":-1}");
    ASSERT_FALSE(bad_u64.has_value());
    EXPECT_EQ(bad_u64.error().code, base::JsonErrorCode::NumberOutOfRange);
    EXPECT_EQ(bad_u64.error().path.view(), "mask");

    auto bad_dom_int = base::from_json_dom<jrt::EnumHolder>(*base::parse_json("{\"color\":\"red\",\"dur\":4.0,\"mask\":0}"));
    ASSERT_FALSE(bad_dom_int.has_value());
    EXPECT_EQ(bad_dom_int.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_dom_int.error().path.view(), "dur");
}

TEST(JsonReflectTest, TaggedVariantsDefaultsAndDuplicateTagPolicy) {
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

    // Duplicate tag with default Error policy fails with DuplicateKey at second tag offset.
    const base::StrView dup_tag_json = "{\"kind\":\"cat\",\"kind\":\"dog\",\"age\":5}";
    auto dup_tag_err = base::from_json<jrt::Pet>(dup_tag_json);
    ASSERT_FALSE(dup_tag_err.has_value());
    EXPECT_EQ(dup_tag_err.error().code, base::JsonErrorCode::DuplicateKey);
    EXPECT_EQ(dup_tag_err.error().path.view(), "kind");
    EXPECT_EQ(dup_tag_err.error().offset, *dup_tag_json.rfind("\"kind\"") + 1);

    // Duplicate tag with LastWins policy selects the last tag (plain struct alts + const_tag alts).
    auto lw_pet = base::from_json<jrt::LastWinsPet>(dup_tag_json);
    ASSERT_TRUE(lw_pet.has_value()) << lw_pet.error().detail.c_str() << " " << lw_pet.error().path.c_str();
    EXPECT_EQ(lw_pet->index(), 1u);
    EXPECT_EQ(std::get<jrt::LastWinsDog>(*lw_pet).age, 5);

    auto lw_score = base::from_json<jrt::LastWinsScoreEvent>("{\"type\":\"note\",\"type\":\"rest\",\"duration\":8}");
    ASSERT_TRUE(lw_score.has_value()) << lw_score.error().detail.c_str();
    EXPECT_EQ(lw_score->index(), 1u);
    EXPECT_EQ(std::get<jrt::LastWinsRestEvent>(*lw_score).duration, 8);

    // Duplicate tag in DOM (unsorted JsonObject with two "kind" entries).
    base::JsonObject dup_dom_obj;
    dup_dom_obj.push_back(base::String("kind"), base::Json("cat"));
    dup_dom_obj.push_back(base::String("kind"), base::Json("dog"));
    dup_dom_obj.push_back(base::String("age"), base::Json(4));
    base::Json dup_dom(base::move(dup_dom_obj));

    auto dup_dom_err = base::from_json_dom<jrt::Pet>(dup_dom);
    ASSERT_FALSE(dup_dom_err.has_value());
    EXPECT_EQ(dup_dom_err.error().code, base::JsonErrorCode::DuplicateKey);

    auto dup_dom_lw = base::from_json_dom<jrt::LastWinsPet>(dup_dom);
    ASSERT_TRUE(dup_dom_lw.has_value());
    EXPECT_EQ(dup_dom_lw->index(), 1u);
    EXPECT_EQ(std::get<jrt::LastWinsDog>(*dup_dom_lw).age, 4);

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

    auto env_null_tag = base::from_json<jrt::OpEnvelope>("{\"ops\":[{\"type\":null,\"count\":9}]}");
    ASSERT_TRUE(env_null_tag.has_value());
    ASSERT_EQ(env_null_tag->ops.size(), 1u);
    EXPECT_EQ(env_null_tag->ops[0].index(), 1u);
    EXPECT_EQ(std::get<jrt::PlainOp>(env_null_tag->ops[0]).count, 9);

    auto env_null_dom = base::from_json_dom<jrt::OpEnvelope>(*base::parse_json("{\"ops\":[{\"type\":null,\"count\":9}]}"));
    ASSERT_TRUE(env_null_dom.has_value());
    EXPECT_EQ(std::get<jrt::PlainOp>(env_null_dom->ops[0]).count, 9);

    // Inner error inside tagged variant must report outer byte offset + full path.
    const base::StrView bad_env_wire = "{\"ops\":[{\"type\":\"special\",\"code\":\"ok\"},{\"count\":\"bad\"}]}";
    const base::usize bad_offset = *bad_env_wire.find("\"bad\"");
    auto bad_env = base::from_json<jrt::OpEnvelope>(bad_env_wire);
    ASSERT_FALSE(bad_env.has_value());
    EXPECT_EQ(bad_env.error().code, base::JsonErrorCode::ExpectedInt);
    EXPECT_EQ(bad_env.error().path.view(), "ops[1].count");
    EXPECT_EQ(bad_env.error().offset, bad_offset);

    auto bad_tag = base::from_json<jrt::Pet>("{\"kind\":\"bird\",\"name\":\"Tweety\"}");
    ASSERT_FALSE(bad_tag.has_value());
    EXPECT_EQ(bad_tag.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_tag.error().path.view(), "kind");

    // 3-arg json_tag with non-empty default tag.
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

    // Non-integer JSON number into variant<String, i32> fails with ExpectedInt.
    auto frac_err = base::from_json<jrt::StrOrInt>("1.5");
    ASSERT_FALSE(frac_err.has_value());
    EXPECT_EQ(frac_err.error().code, base::JsonErrorCode::ExpectedInt);

    auto bad_kind = base::from_json<jrt::StrOrInt>("true");
    ASSERT_FALSE(bad_kind.has_value());
    EXPECT_EQ(bad_kind.error().code, base::JsonErrorCode::ConstraintViolated);

    // Custom JsonCodec with public JsonKindMask::String inside by_kind variant.
    auto frac_ok = base::from_json<jrt::FractionOrInt>("\"3/4\"");
    ASSERT_TRUE(frac_ok.has_value());
    EXPECT_EQ(frac_ok->index(), 0u);
    EXPECT_EQ(std::get<jrt::Fraction>(*frac_ok), (jrt::Fraction{3, 4}));
    auto frac_num = base::from_json<jrt::FractionOrInt>("7");
    ASSERT_TRUE(frac_num.has_value());
    EXPECT_EQ(frac_num->index(), 1u);
    EXPECT_EQ(std::get<base::i32>(*frac_num), 7);

    // MultiKind: bool / f64 / String / Vec<i32> / Point.
    const base::Json d_dbl = base::to_json_dom(jrt::MultiKind{base::f64{2.0}});
    EXPECT_TRUE(d_dbl.is_double());
    auto d_dbl_back = base::from_json_dom<jrt::MultiKind>(d_dbl);
    ASSERT_TRUE(d_dbl_back.has_value());
    EXPECT_EQ(d_dbl_back->index(), 1u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*d_dbl_back), 2.0);

    auto t_dbl = base::from_json<jrt::MultiKind>("2.5");
    ASSERT_TRUE(t_dbl.has_value());
    EXPECT_EQ(t_dbl->index(), 1u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*t_dbl), 2.5);

    auto t_arr = base::from_json<jrt::MultiKind>("[1,2]");
    ASSERT_TRUE(t_arr.has_value());
    EXPECT_EQ(t_arr->index(), 3u);

    auto t_obj = base::from_json<jrt::MultiKind>("{\"x\":3,\"y\":4}");
    ASSERT_TRUE(t_obj.has_value());
    EXPECT_EQ(t_obj->index(), 4u);
    EXPECT_EQ(std::get<jrt::Point>(*t_obj), (jrt::Point{3, 4}));

    // variant<String, f64>: integer token 42 decodes into f64 on both text and DOM.
    auto sd_text = base::from_json<jrt::StrOrDouble>("42");
    ASSERT_TRUE(sd_text.has_value());
    EXPECT_EQ(sd_text->index(), 1u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*sd_text), 42.0);

    auto sd_dom = base::from_json_dom<jrt::StrOrDouble>(base::Json(42));
    ASSERT_TRUE(sd_dom.has_value());
    EXPECT_EQ(sd_dom->index(), 1u);
    EXPECT_DOUBLE_EQ(std::get<base::f64>(*sd_dom), 42.0);
}

TEST(JsonReflectTest, KvMapOptionalNullableDuplicatesAndCodecFallbacks) {
    jrt::KvMapHolder kv;
    kv.base_map.push_back({base::String("second"), 2});
    kv.base_map.push_back({base::String("first"), 1});
    kv.std_map.push_back({"b", 20});
    kv.std_map.push_back({"a", 10});
    kv.opt_std_map.emplace(std::vector<std::pair<std::string, base::i32>>{{"z", 9}, {"a", 1}});
    base::Vec<base::Pair<base::String, base::i32>> nvec;
    nvec.push_back({base::String("k"), 5});
    kv.nullable_base_map.emplace(base::move(nvec));

    const base::String wire = base::to_json(kv);
    EXPECT_EQ(wire.view(), "{\"base_map\":{\"second\":2,\"first\":1},\"std_map\":{\"b\":20,\"a\":10},"
                           "\"opt_std_map\":{\"z\":9,\"a\":1},\"nullable_base_map\":{\"k\":5}}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(kv)).view(), wire.view());

    auto back = base::from_json<jrt::KvMapHolder>(wire.view());
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, kv);

    auto back_dom = base::from_json_dom<jrt::KvMapHolder>(base::to_json_dom(kv));
    ASSERT_TRUE(back_dom.has_value());
    EXPECT_EQ(*back_dom, kv);

    // Optional & JsonNullable KV maps absent / null.
    auto kv_absent_null = base::from_json<jrt::KvMapHolder>("{\"base_map\":{},\"std_map\":{},\"nullable_base_map\":null}");
    ASSERT_TRUE(kv_absent_null.has_value());
    EXPECT_FALSE(kv_absent_null->opt_std_map.has_value());
    EXPECT_TRUE(kv_absent_null->nullable_base_map.is_null());
    EXPECT_EQ(base::to_json(*kv_absent_null).view(), "{\"base_map\":{},\"std_map\":{},\"nullable_base_map\":null}");
    EXPECT_EQ(base::dump_json(base::to_json_dom(*kv_absent_null)).view(), "{\"base_map\":{},\"std_map\":{},\"nullable_base_map\":null}");

    // Duplicate key in KV map rejected with DuplicateKey + exact key byte offset!
    const base::StrView dup_kv_json = "{\"base_map\":{\"dup\":1,\"dup\":2},\"std_map\":{}}";
    auto dup_kv = base::from_json<jrt::KvMapHolder>(dup_kv_json);
    ASSERT_FALSE(dup_kv.has_value());
    EXPECT_EQ(dup_kv.error().code, base::JsonErrorCode::DuplicateKey);
    EXPECT_EQ(dup_kv.error().path.view(), "base_map.dup");
    EXPECT_EQ(dup_kv.error().offset, *dup_kv_json.rfind("\"dup\"") + 1);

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

    // Symmetric decode-only JsonCodec fallbacks (read-only text AND read-only DOM, without write!).
    const base::StrView dec_only_json = "{\"from_text\":7,\"from_dom\":5}";
    auto dec_text = base::from_json<jrt::DecodeOnlyEnvelope>(dec_only_json);
    ASSERT_TRUE(dec_text.has_value());
    EXPECT_EQ(dec_text->from_text.v, 70);
    EXPECT_EQ(dec_text->from_dom.v, 105);

    auto dec_dom = base::from_json_dom<jrt::DecodeOnlyEnvelope>(*base::parse_json(dec_only_json));
    ASSERT_TRUE(dec_dom.has_value());
    EXPECT_EQ(dec_dom->from_text.v, 70);
    EXPECT_EQ(dec_dom->from_dom.v, 105);
}

TEST(JsonReflectTest, ConstraintsBoundsHeapCheckAndValidateHook) {
    // "caf\xC3\xA9" = 5 UTF-8 bytes, 4 Unicode codepoints (passes max_chars(4)).
    // "\xF0\x9F\x8E\xB5\xF0\x9F\x8E\xB6" = 8 UTF-8 bytes, 2 codepoints (passes max_chars(2)).
    const base::StrView valid_json = "{\"min_val\":2,\"max_val\":10,\"level\":10,\"gain\":-12.5,"
                                     "\"title\":\"caf\xC3\xA9\",\"tags\":[1],\"code\":\"EN-42\",\"even_num\":8,"
                                     "\"opt_percent\":100,\"opt_note\":\"\xF0\x9F\x8E\xB5\xF0\x9F\x8E\xB6\",\"nullable_rank\":5}";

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

    // JsonNullable engaged out of range fails constraint with actual bounds in detail.
    auto bad_nullable = base::from_json<jrt::ConstrainedConfig>("{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\","
                                                                "\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2,\"nullable_rank\":9}");
    ASSERT_FALSE(bad_nullable.has_value());
    EXPECT_EQ(bad_nullable.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_nullable.error().path.view(), "nullable_rank");
    EXPECT_EQ(bad_nullable.error().detail.view(), "expected 1..5");

    // json_range failure includes actual bounds.
    auto bad_level = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":11,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_level.has_value());
    EXPECT_EQ(bad_level.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_level.error().path.view(), "level");
    EXPECT_EQ(bad_level.error().detail.view(), "expected 1..10");

    auto bad_opt_pct = base::from_json<jrt::ConstrainedConfig>("{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\","
                                                               "\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2,\"opt_percent\":101}");
    ASSERT_FALSE(bad_opt_pct.has_value());
    EXPECT_EQ(bad_opt_pct.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_opt_pct.error().path.view(), "opt_percent");
    EXPECT_EQ(bad_opt_pct.error().detail.view(), "expected 0..100");

    // json_max_chars UTF-8 codepoint failure includes actual limit.
    auto bad_chars = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"caf\xC3\xA9!\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_chars.has_value());
    EXPECT_EQ(bad_chars.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_chars.error().path.view(), "title");
    EXPECT_EQ(bad_chars.error().detail.view(), "expected at most 4 Unicode characters");

    // json_non_empty failure on sequence.
    auto bad_empty = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[],\"code\":\"EN-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_empty.has_value());
    EXPECT_EQ(bad_empty.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_empty.error().path.view(), "tags");

    // json_check returning a heap-allocated temporary base::String (no dangling StrView!).
    auto bad_code = base::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"XX-1\",\"even_num\":2}");
    ASSERT_FALSE(bad_code.has_value());
    EXPECT_EQ(bad_code.error().code, base::JsonErrorCode::ConstraintViolated);
    EXPECT_EQ(bad_code.error().path.view(), "code");
    EXPECT_EQ(bad_code.error().detail.view(), "code 'XX-1' must start with EN- prefix (heap-allocated diagnostic)");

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

struct NestedLeaf {
    base::String tag{};
    base::i32 weight = 1;

    bool operator==(const NestedLeaf &) const = default;
};

struct NestedBranch {
    base::String name{};
    base::Vec<NestedLeaf> leaves{};

    bool operator==(const NestedBranch &) const = default;
};

struct NestedRoot {
    base::String title{};
    base::Vec<NestedBranch> branches{};

    bool operator==(const NestedRoot &) const = default;
};

struct DefaultChild {
    base::i32 x = 4;
    base::Optional<base::i32> opt{};

    bool operator==(const DefaultChild &) const = default;
};

struct CustomInitParent {
    DefaultChild child{.x = 99, .opt = 7};

    bool operator==(const CustomInitParent &) const = default;
};

struct DupNestedHolder {
    DefaultChild child{};

    bool operator==(const DupNestedHolder &) const = default;
};

struct DirectVecOptDoc {
    base::Vec<base::i32> vi32{};
    base::Vec<base::i64> vi64{};
    base::Vec<base::f64> vf64{};
    base::Vec<base::String> vstr{};
    base::Optional<DefaultChild> opt_child{};
    base::Optional<base::i32> sk0{};
    base::Optional<base::i32> sk1{};
    base::Optional<base::i32> sk2{};
    base::Optional<base::i32> sk3{};
    base::i32 tail = 0;

    bool operator==(const DirectVecOptDoc &) const = default;
};

struct Wide70Doc {
    base::i32 f00 = 0, f01 = 0, f02 = 0, f03 = 0, f04 = 0, f05 = 0, f06 = 0, f07 = 0, f08 = 0, f09 = 0;
    base::i32 f10 = 0, f11 = 0, f12 = 0, f13 = 0, f14 = 0, f15 = 0, f16 = 0, f17 = 0, f18 = 0, f19 = 0;
    base::i32 f20 = 0, f21 = 0, f22 = 0, f23 = 0, f24 = 0, f25 = 0, f26 = 0, f27 = 0, f28 = 0, f29 = 0;
    base::i32 f30 = 0, f31 = 0, f32 = 0, f33 = 0, f34 = 0, f35 = 0, f36 = 0, f37 = 0, f38 = 0, f39 = 0;
    base::i32 f40 = 0, f41 = 0, f42 = 0, f43 = 0, f44 = 0, f45 = 0, f46 = 0, f47 = 0, f48 = 0, f49 = 0;
    base::i32 f50 = 0, f51 = 0, f52 = 0, f53 = 0, f54 = 0, f55 = 0, f56 = 0, f57 = 0, f58 = 0, f59 = 0;
    base::i32 f60 = 0, f61 = 0, f62 = 0, f63 = 0, f64 = 0, f65 = 0, f66 = 0, f67 = 0, f68 = 0, f69 = 0;

    bool operator==(const Wide70Doc &) const = default;
};

struct EmptyKeyDoc {
    base::i32 ab = 0;
    base::String empty_k{};

    bool operator==(const EmptyKeyDoc &) const = default;
};

struct ReallocatingCustomField {
    base::StrBuf *ext_buf = nullptr;
    base::String *observed_view = nullptr;
    base::i32 value = 0;
};

struct CustomCallbackDoc {
    base::i32 before = 1;
    ReallocatingCustomField custom{};
    base::i32 after = 2;
};

enum class OrAccumFlags : base::u32 {
    None = 0,
    Read = 1,
    Write = 2,
};

struct LastWinsCodecEnumDoc {
    OrAccumFlags flags = OrAccumFlags::None;
};

struct MutableInner {
    base::i32 a = 5;
    mutable base::i32 cache = 0;
};

struct SkippedMutableInner {
    base::i32 a = 7;
    mutable base::i32 cache = 0;
};

struct OuterWithMutable {
    MutableInner inner{};
    SkippedMutableInner skipped_inner{};
    mutable DefaultChild direct_mut{};
};

} // namespace

template <>
struct base::JsonCodec<ReallocatingCustomField> {
    static void write(base::JsonWriter &w, const ReallocatingCustomField &v) {
        w.write_int(v.value);
        if (v.observed_view) {
            *v.observed_view = base::String(w.view());
        }
        if (v.ext_buf) {
            // Observe synced external buffer and force heap reallocation mid-struct-encode.
            const base::usize cur_sz = v.ext_buf->size();
            v.ext_buf->reserve(cur_sz + 8192);
        }
    }
};

template <>
struct base::JsonCodec<OrAccumFlags> {
    static bool read(base::JsonReader &r, OrAccumFlags &out) {
        base::u64 bits = 0;
        if (!r.read_u64(bits)) return false;
        // Deliberately ORs into out to verify LastWins supplies a fresh default value per occurrence.
        out = static_cast<OrAccumFlags>(static_cast<base::u32>(out) | static_cast<base::u32>(bits));
        return true;
    }

    static bool read_dom(base::JsonRef ref, OrAccumFlags &out, base::JsonDecodeError &) {
        const auto bits = ref.try_int<base::u32>();
        if (!bits) return false;
        out = static_cast<OrAccumFlags>(static_cast<base::u32>(out) | *bits);
        return true;
    }

    static void write(base::JsonWriter &w, OrAccumFlags v) { w.write_u64(static_cast<base::u32>(v)); }
};

template <>
struct base::JsonMeta<LastWinsCodecEnumDoc> {
    static constexpr base::JsonDuplicatePolicy duplicate = base::JsonDuplicatePolicy::LastWins;
};

template <>
struct base::JsonMeta<SkippedMutableInner> {
    static constexpr auto fields = base::json_fields(base::json_field(&SkippedMutableInner::cache, base::json_skip));
};

template <>
struct base::JsonMeta<DefaultChild> {
    static constexpr base::JsonMissingPolicy missing = base::JsonMissingPolicy::Keep;
};

template <>
struct base::JsonMeta<DupNestedHolder> {
    static constexpr base::JsonDuplicatePolicy duplicate = base::JsonDuplicatePolicy::LastWins;
};

template <>
struct base::JsonMeta<Wide70Doc> {
    static constexpr base::JsonMissingPolicy missing = base::JsonMissingPolicy::Keep;
    static constexpr auto fields = base::json_fields(base::json_field(&Wide70Doc::f69));
};

template <>
struct base::JsonMeta<EmptyKeyDoc> {
    static constexpr auto fields = base::json_fields(base::json_field(&EmptyKeyDoc::empty_k, base::json_key("")));
};

namespace {

TEST(JsonReflectTest, DirectDispatchEdgeCasesRecursiveWideAndKvMapScale) {
    // 1. Multi-level Vec<NestedStruct> (exercises VecNestedObject sub_desc_fn & mutate_fn on encode & decode).
    {
        NestedRoot root;
        root.title = "root";
        NestedBranch b1;
        b1.name = "b1";
        b1.leaves.push_back(NestedLeaf{base::String("l1"), 10});
        b1.leaves.push_back(NestedLeaf{base::String("l2"), 20});
        NestedBranch b2;
        b2.name = "b2";
        root.branches.push_back(base::move(b1));
        root.branches.push_back(base::move(b2));

        const base::String wire = base::to_json(root);
        auto dec_text = base::from_json<NestedRoot>(wire.view());
        ASSERT_TRUE(dec_text.has_value()) << dec_text.error().detail.c_str();
        EXPECT_EQ(*dec_text, root);

        auto dec_dom = base::from_json_dom<NestedRoot>(*base::parse_json(wire.view()));
        ASSERT_TRUE(dec_dom.has_value());
        EXPECT_EQ(*dec_dom, root);

        const base::StrView bad_nested = R"({"title":"root","branches":[{"name":"b1","leaves":[{"tag":"ok","weight":"nope"}]}]})";
        auto bad_dec = base::from_json<NestedRoot>(bad_nested);
        ASSERT_FALSE(bad_dec.has_value());
        EXPECT_EQ(bad_dec.error().code, base::JsonErrorCode::ExpectedInt);
        EXPECT_EQ(bad_dec.error().path.view(), "branches[0].leaves[0].weight");
    }

    // 2. Custom non-default nested struct member initializer must reset to Child{} when present as {}.
    {
        auto dec = base::from_json<CustomInitParent>(R"({"child":{}})");
        ASSERT_TRUE(dec.has_value());
        EXPECT_EQ(dec->child.x, 4);
        EXPECT_FALSE(dec->child.opt.has_value());
    }

    // 3. LastWins duplicate on nested struct must reset omitted optional fields.
    {
        auto dec = base::from_json<DupNestedHolder>(R"({"child":{"x":5,"opt":9},"child":{"x":2}})");
        ASSERT_TRUE(dec.has_value());
        EXPECT_EQ(dec->child.x, 2);
        EXPECT_FALSE(dec->child.opt.has_value());
    }

    // 4. Direct Vec<i32/i64/f64/String>, Optional<NestedStruct>, and speculative probe skipping >3 optionals.
    {
        DirectVecOptDoc doc;
        doc.vi32.push_back(-1);
        doc.vi32.push_back(42);
        doc.vi64.push_back(1234567890123LL);
        doc.vf64.push_back(1.5);
        doc.vf64.push_back(-0.25);
        doc.vstr.push_back("alpha");
        doc.vstr.push_back("beta");
        doc.opt_child = DefaultChild{11, 22};
        doc.tail = 77;

        const base::String wire = base::to_json(doc);
        auto dec_text = base::from_json<DirectVecOptDoc>(wire.view());
        ASSERT_TRUE(dec_text.has_value()) << dec_text.error().detail.c_str();
        EXPECT_EQ(*dec_text, doc);

        auto dec_dom = base::from_json_dom<DirectVecOptDoc>(*base::parse_json(wire.view()));
        ASSERT_TRUE(dec_dom.has_value());
        EXPECT_EQ(*dec_dom, doc);

        // Error path fidelity for direct Vec<f64> and Optional<NestedStruct>.
        auto bad_vec = base::from_json<DirectVecOptDoc>(R"({"vi32":[],"vi64":[],"vf64":[1.0,"bad"],"vstr":[],"tail":1})");
        ASSERT_FALSE(bad_vec.has_value());
        EXPECT_EQ(bad_vec.error().path.view(), "vf64[1]");

        auto bad_opt = base::from_json<DirectVecOptDoc>(R"({"vi32":[],"vi64":[],"vf64":[],"vstr":[],"opt_child":{"x":"bad"},"tail":1})");
        ASSERT_FALSE(bad_opt.has_value());
        EXPECT_EQ(bad_opt.error().path.view(), "opt_child.x");
    }

    // 5. Wide struct (> 64 fields) exercises decode_object_text_wide.
    {
        Wide70Doc w{};
        w.f00 = 1;
        w.f68 = 68;
        w.f69 = 69;
        const base::String wire = base::to_json(w);
        auto dec = base::from_json<Wide70Doc>(wire.view());
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str();
        EXPECT_EQ(*dec, w);

        auto dup_err = base::from_json<Wide70Doc>(R"({"f68":1,"f68":2,"f69":3})");
        ASSERT_FALSE(dup_err.has_value());
        EXPECT_EQ(dup_err.error().code, base::JsonErrorCode::DuplicateKey);
        EXPECT_EQ(dup_err.error().path.view(), "f68");
    }

    // 6. Speculative probe fallbacks: escaped key matching wire name and empty key "".
    {
        auto dec = base::from_json<EmptyKeyDoc>(R"({"a\u0062" : 12 , "" : "ok"})");
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str();
        EXPECT_EQ(dec->ab, 12);
        EXPECT_EQ(dec->empty_k.view(), "ok");
        EXPECT_EQ(base::to_json(*dec).view(), R"({"ab":12,"":"ok"})");
    }

    // 7. Large JsonKvMap (2,000 keys) O(N) hash-indexed duplicate detection & order preservation.
    {
        base::StrBuf sb;
        sb.push_back('{');
        for (int i = 0; i < 2000; ++i) {
            if (i != 0) sb.push_back(',');
            base::format_to(sb, "\"k_{}\":{}", i, i * 3);
        }
        sb.push_back('}');

        auto ok = base::from_json<base::JsonKvMap<base::i32>>(sb.view());
        ASSERT_TRUE(ok.has_value()) << ok.error().detail.c_str();
        ASSERT_EQ(ok->size(), 2000u);
        EXPECT_EQ(ok->entries[0].first.view(), "k_0");
        EXPECT_EQ(ok->entries[0].second, 0);
        EXPECT_EQ(ok->entries[1999].first.view(), "k_1999");
        EXPECT_EQ(ok->entries[1999].second, 5997);

        auto ok_dom = base::from_json_dom<base::JsonKvMap<base::i32>>(*base::parse_json(sb.view()));
        ASSERT_TRUE(ok_dom.has_value());
        EXPECT_EQ(*ok_dom, *ok);

        // Duplicate key at the very end must be rejected in O(N).
        base::StrBuf dup_sb;
        dup_sb.append(sb.view().substr(0, sb.size() - 1));
        dup_sb.append(",\"k_0\":999}");
        auto dup = base::from_json<base::JsonKvMap<base::i32>>(dup_sb.view());
        ASSERT_FALSE(dup.has_value());
        EXPECT_EQ(dup.error().code, base::JsonErrorCode::DuplicateKey);
        EXPECT_EQ(dup.error().path.view(), "k_0");
    }

    // 8. Custom JsonCodec::write observing/reallocating external StrBuf & calling w.view() mid-encode.
    for (int indent : {-1, 2}) {
        base::StrBuf ext;
        base::String seen_view;
        CustomCallbackDoc doc{.before = 1, .custom = {.ext_buf = &ext, .observed_view = &seen_view, .value = 42}, .after = 2};
        base::JsonWriter w(ext, {.indent = indent});
        base::to_json(w, doc);
        if (indent < 0) {
            EXPECT_EQ(ext.view(), R"({"before":1,"custom":42,"after":2})");
            EXPECT_EQ(seen_view.view(), R"({"before":1,"custom":42)");
        } else {
            EXPECT_EQ(ext.view(), "{\n  \"before\": 1,\n  \"custom\": 42,\n  \"after\": 2\n}");
        }

        // Owned JsonWriter calling w.view() inside custom codec callback.
        base::String owned_seen;
        CustomCallbackDoc owned_doc{.before = 3, .custom = {.ext_buf = nullptr, .observed_view = &owned_seen, .value = 9}, .after = 4};
        base::JsonWriter ow({.indent = indent});
        base::to_json(ow, owned_doc);
        if (indent < 0) {
            EXPECT_EQ(ow.view(), R"({"before":3,"custom":9,"after":4})");
            EXPECT_EQ(owned_seen.view(), R"({"before":3,"custom":9)");
        }
    }

    // 9. Custom JsonCodec on enum under LastWins must receive a fresh default value per duplicate key.
    {
        const base::StrView dup_flags = R"({"flags":1,"flags":2})";
        auto dec_text = base::from_json<LastWinsCodecEnumDoc>(dup_flags);
        ASSERT_TRUE(dec_text.has_value());
        EXPECT_EQ(dec_text->flags, OrAccumFlags::Write);

        auto dec_dom = base::from_json_dom<LastWinsCodecEnumDoc>(*base::parse_json(dup_flags));
        ASSERT_TRUE(dec_dom.has_value());
        EXPECT_EQ(dec_dom->flags, OrAccumFlags::Write);
    }

    // 10. Nested reflected aggregates containing mutable members (skipped or unskipped) must compile & round-trip.
    {
        const base::StrView raw = R"({"inner":{"a":11,"cache":3},"skipped_inner":{"a":19},"direct_mut":{"x":23}})";
        auto dec_text = base::from_json<OuterWithMutable>(raw);
        ASSERT_TRUE(dec_text.has_value()) << dec_text.error().detail.c_str();
        EXPECT_EQ(dec_text->inner.a, 11);
        EXPECT_EQ(dec_text->inner.cache, 3);
        EXPECT_EQ(dec_text->skipped_inner.a, 19);
        EXPECT_EQ(dec_text->skipped_inner.cache, 0);
        EXPECT_EQ(dec_text->direct_mut.x, 23);

        auto dec_dom = base::from_json_dom<OuterWithMutable>(*base::parse_json(raw));
        ASSERT_TRUE(dec_dom.has_value()) << dec_dom.error().detail.c_str();
        EXPECT_EQ(dec_dom->inner.a, 11);
        EXPECT_EQ(dec_dom->skipped_inner.a, 19);
        EXPECT_EQ(dec_dom->direct_mut.x, 23);
    }
}

TEST(JsonReflectTest, NullPolicyRejectTypeWide) {
    // Absent fields succeed and leave all Optionals empty and JsonNullable absent.
    {
        auto dec = base::from_json<jrt::StrictNullDoc>("{}");
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str();
        EXPECT_FALSE(dec->flag.has_value());
        EXPECT_FALSE(dec->count.has_value());
        EXPECT_FALSE(dec->label.has_value());
        EXPECT_FALSE(dec->pt.has_value());
        EXPECT_FALSE(dec->nums.has_value());
        EXPECT_FALSE(dec->frac.has_value());
        EXPECT_FALSE(dec->std_label.has_value());
        EXPECT_FALSE(dec->std_num.has_value());
        EXPECT_FALSE(dec->kv.has_value());
        EXPECT_FALSE(dec->j.has_value());
        EXPECT_FALSE(dec->raw.has_value());
        EXPECT_TRUE(dec->nullable_val.is_absent());
        EXPECT_TRUE(dec->nullable_json.is_absent());

        auto dom_dec = base::from_json_dom<jrt::StrictNullDoc>(*base::parse_json("{}"));
        ASSERT_TRUE(dom_dec.has_value()) << dom_dec.error().detail.c_str();
        EXPECT_EQ(*dom_dec, *dec);
    }

    // JsonNullable still accepts explicit JSON null even under JsonNullPolicy::Reject.
    {
        const base::StrView wire = R"({"nullable_val":null,"nullable_json":null})";
        auto dec = base::from_json<jrt::StrictNullDoc>(wire);
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str();
        EXPECT_TRUE(dec->nullable_val.is_null());
        EXPECT_TRUE(dec->nullable_json.is_null());

        auto dom_dec = base::from_json_dom<jrt::StrictNullDoc>(*base::parse_json(wire));
        ASSERT_TRUE(dom_dec.has_value()) << dom_dec.error().detail.c_str();
        EXPECT_TRUE(dom_dec->nullable_val.is_null());
        EXPECT_TRUE(dom_dec->nullable_json.is_null());
    }

    // Valid non-null values decode cleanly across both text and DOM (including Optional<base::Json> and Optional<base::JsonRaw>).
    {
        const base::StrView wire =
            R"({"flag":true,"count":-7,"big":-9000000000,"ucount":42,"ubig":9000000000,"ratio_f32":1.5,"ratio":2.25,"label":"hi","pt":{"x":3,"y":4},"nums":[1,2],"frac":"3/4","std_label":"std","std_num":9,"kv":{"k":11},"j":42,"raw":[1,2],"nullable_val":5,"nullable_json":"ok"})";
        auto dec = base::from_json<jrt::StrictNullDoc>(wire);
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str() << " at " << dec.error().path.c_str();
        EXPECT_EQ(dec->flag, base::Optional<bool>(true));
        EXPECT_EQ(dec->count, base::Optional<base::i32>(-7));
        EXPECT_EQ(dec->big, base::Optional<base::i64>(-9000000000LL));
        EXPECT_EQ(dec->ucount, base::Optional<base::u32>(42u));
        EXPECT_EQ(dec->ubig, base::Optional<base::u64>(9000000000ULL));
        EXPECT_EQ(dec->ratio_f32, base::Optional<base::f32>(1.5f));
        EXPECT_EQ(dec->ratio, base::Optional<base::f64>(2.25));
        EXPECT_EQ(dec->label, base::Optional<base::String>(base::String("hi")));
        EXPECT_EQ(dec->pt, base::Optional<jrt::Point>(jrt::Point{3, 4}));
        ASSERT_TRUE(dec->nums.has_value());
        EXPECT_EQ(dec->nums->size(), 2u);
        EXPECT_EQ(dec->frac, base::Optional<jrt::Fraction>(jrt::Fraction{3, 4}));
        EXPECT_EQ(dec->std_label, std::optional<std::string>("std"));
        EXPECT_EQ(dec->std_num, std::optional<int>(9));
        ASSERT_TRUE(dec->kv.has_value());
        ASSERT_EQ(dec->kv->size(), 1u);
        EXPECT_EQ((*dec->kv)[0].second, 11);
        ASSERT_TRUE(dec->j.has_value());
        EXPECT_EQ(dec->j->try_i64(), base::Optional<base::i64>(42));
        ASSERT_TRUE(dec->raw.has_value());
        EXPECT_EQ(dec->raw->json.view(), "[1,2]");
        EXPECT_EQ(dec->nullable_val, base::JsonNullable<base::i32>::of(5));
        EXPECT_EQ(dec->nullable_json, base::JsonNullable<base::Json>::of(base::Json("ok")));

        auto dom_dec = base::from_json_dom<jrt::StrictNullDoc>(*base::parse_json(wire));
        ASSERT_TRUE(dom_dec.has_value()) << dom_dec.error().detail.c_str();
        EXPECT_EQ(*dom_dec, *dec);
    }

    // Explicit null on any Optional field must fail with inner Expected* code (or ConstraintViolated for null-accepting inner types), exact path, and exact offset.
    struct RejectCase {
        base::StrView json;
        base::StrView field;
        base::JsonErrorCode expected_code;
    };

    const RejectCase cases[] = {
        {R"({"flag": null})", "flag", base::JsonErrorCode::ExpectedBool},
        {R"({"count": null})", "count", base::JsonErrorCode::ExpectedInt},
        {R"({"big": null})", "big", base::JsonErrorCode::ExpectedInt},
        {R"({"ucount": null})", "ucount", base::JsonErrorCode::ExpectedInt},
        {R"({"ubig": null})", "ubig", base::JsonErrorCode::ExpectedInt},
        {R"({"ratio_f32": null})", "ratio_f32", base::JsonErrorCode::ExpectedNumber},
        {R"({"ratio": null})", "ratio", base::JsonErrorCode::ExpectedNumber},
        {R"({"label": null})", "label", base::JsonErrorCode::ExpectedString},
        {R"({"pt": null})", "pt", base::JsonErrorCode::ExpectedObject},
        {R"({"nums": null})", "nums", base::JsonErrorCode::ExpectedArray},
        {R"({"frac": null})", "frac", base::JsonErrorCode::ExpectedString},
        {R"({"std_label": null})", "std_label", base::JsonErrorCode::ExpectedString},
        {R"({"std_num": null})", "std_num", base::JsonErrorCode::ExpectedInt},
        {R"({"kv": null})", "kv", base::JsonErrorCode::ExpectedObject},
        {R"({"j": null})", "j", base::JsonErrorCode::ConstraintViolated},
        {R"({"raw": null})", "raw", base::JsonErrorCode::ConstraintViolated},
    };
    for (const RejectCase &c : cases) {
        const base::Optional<base::usize> null_off = c.json.find("null");
        ASSERT_TRUE(null_off.has_value());

        auto text_res = base::from_json<jrt::StrictNullDoc>(c.json);
        ASSERT_FALSE(text_res.has_value()) << c.field.data();
        EXPECT_EQ(text_res.error().code, c.expected_code) << c.field.data();
        EXPECT_EQ(text_res.error().path.view(), c.field) << c.field.data();
        EXPECT_EQ(text_res.error().offset, *null_off) << c.field.data();
        if (c.expected_code == base::JsonErrorCode::ConstraintViolated) {
            EXPECT_EQ(text_res.error().detail.view(), "unexpected null") << c.field.data();
        }

        auto dom_parsed = base::parse_json(c.json);
        ASSERT_TRUE(dom_parsed.has_value());
        auto dom_res = base::from_json_dom<jrt::StrictNullDoc>(*dom_parsed);
        ASSERT_FALSE(dom_res.has_value()) << c.field.data();
        EXPECT_EQ(dom_res.error().code, c.expected_code) << c.field.data();
        EXPECT_EQ(dom_res.error().path.view(), c.field) << c.field.data();
        if (c.expected_code == base::JsonErrorCode::ConstraintViolated) {
            EXPECT_EQ(dom_res.error().detail.view(), "unexpected null") << c.field.data();
        }
    }

    // Nested struct paths & offsets under JsonNullPolicy::Reject.
    {
        const base::StrView null_child = R"({"child": null})";
        auto t_res = base::from_json<jrt::StrictNullParent>(null_child);
        ASSERT_FALSE(t_res.has_value());
        EXPECT_EQ(t_res.error().code, base::JsonErrorCode::ExpectedObject);
        EXPECT_EQ(t_res.error().path.view(), "child");
        EXPECT_EQ(t_res.error().offset, *null_child.find("null"));

        auto d_res = base::from_json_dom<jrt::StrictNullParent>(*base::parse_json(null_child));
        ASSERT_FALSE(d_res.has_value());
        EXPECT_EQ(d_res.error().code, base::JsonErrorCode::ExpectedObject);
        EXPECT_EQ(d_res.error().path.view(), "child");

        const base::StrView nested_bad = R"({"child": {"count": null}})";
        auto nt_res = base::from_json<jrt::StrictNullParent>(nested_bad);
        ASSERT_FALSE(nt_res.has_value());
        EXPECT_EQ(nt_res.error().code, base::JsonErrorCode::ExpectedInt);
        EXPECT_EQ(nt_res.error().path.view(), "child.count");
        EXPECT_EQ(nt_res.error().offset, *nested_bad.find("null"));

        auto nd_res = base::from_json_dom<jrt::StrictNullParent>(*base::parse_json(nested_bad));
        ASSERT_FALSE(nd_res.has_value());
        EXPECT_EQ(nd_res.error().code, base::JsonErrorCode::ExpectedInt);
        EXPECT_EQ(nd_res.error().path.view(), "child.count");

        const base::StrView nested_nullable_ok = R"({"child": {"nullable_val": null}})";
        auto ok_t = base::from_json<jrt::StrictNullParent>(nested_nullable_ok);
        ASSERT_TRUE(ok_t.has_value()) << ok_t.error().detail.c_str();
        ASSERT_TRUE(ok_t->child.has_value());
        EXPECT_TRUE(ok_t->child->nullable_val.is_null());

        auto ok_d = base::from_json_dom<jrt::StrictNullParent>(*base::parse_json(nested_nullable_ok));
        ASSERT_TRUE(ok_d.has_value()) << ok_d.error().detail.c_str();
        ASSERT_TRUE(ok_d->child.has_value());
        EXPECT_TRUE(ok_d->child->nullable_val.is_null());
    }
}

TEST(JsonReflectTest, PerFieldRejectNullModifier) {
    // Absent fields and null on untagged loose_i32 + nullable_str succeed.
    {
        const base::StrView wire = R"({"loose_i32":null,"nullable_str":null})";
        auto dec = base::from_json<jrt::PerFieldNullDoc>(wire);
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str();
        EXPECT_FALSE(dec->strict_i32.has_value());
        EXPECT_FALSE(dec->loose_i32.has_value());
        EXPECT_FALSE(dec->strict_str.has_value());
        EXPECT_FALSE(dec->strict_bool.has_value());
        EXPECT_FALSE(dec->strict_vec.has_value());
        EXPECT_FALSE(dec->strict_pt.has_value());
        EXPECT_FALSE(dec->strict_frac.has_value());
        EXPECT_FALSE(dec->strict_std_opt.has_value());
        EXPECT_FALSE(dec->strict_ranged.has_value());
        EXPECT_FALSE(dec->strict_json.has_value());
        EXPECT_TRUE(dec->nullable_str.is_null());

        auto dom_dec = base::from_json_dom<jrt::PerFieldNullDoc>(*base::parse_json(wire));
        ASSERT_TRUE(dom_dec.has_value()) << dom_dec.error().detail.c_str();
        EXPECT_EQ(*dom_dec, *dec);
    }

    // Valid values for all fields (including constrained strict_ranged and strict_json) succeed.
    {
        const base::StrView wire =
            R"({"strict_i32":1,"loose_i32":2,"strict_str":"ok","strict_bool":false,"strict_vec":[7,8],"strict_pt":{"x":1,"y":2},"strict_frac":"2/3","strict_std_opt":5,"strict_ranged":9,"strict_json":42,"nullable_str":"hi"})";
        auto dec = base::from_json<jrt::PerFieldNullDoc>(wire);
        ASSERT_TRUE(dec.has_value()) << dec.error().detail.c_str();
        EXPECT_EQ(dec->strict_i32, base::Optional<base::i32>(1));
        EXPECT_EQ(dec->strict_bool, base::Optional<bool>(false));
        EXPECT_EQ(dec->strict_ranged, base::Optional<base::i32>(9));
        ASSERT_TRUE(dec->strict_json.has_value());
        EXPECT_EQ(dec->strict_json->try_i64(), base::Optional<base::i64>(42));
        EXPECT_EQ(dec->nullable_str, base::JsonNullable<base::String>::of(base::String("hi")));

        auto dom_dec = base::from_json_dom<jrt::PerFieldNullDoc>(*base::parse_json(wire));
        ASSERT_TRUE(dom_dec.has_value()) << dom_dec.error().detail.c_str();
        EXPECT_EQ(*dom_dec, *dec);
    }

    // Explicit null on every json_reject_null field fails on both text and DOM with exact code, path, and offset.
    struct FieldRejectCase {
        base::StrView json;
        base::StrView field;
        base::JsonErrorCode expected_code;
    };

    const FieldRejectCase cases[] = {
        {R"({"loose_i32":null,"strict_i32":null})", "strict_i32", base::JsonErrorCode::ExpectedInt},
        {R"({"strict_str": null})", "strict_str", base::JsonErrorCode::ExpectedString},
        {R"({"strict_bool": null})", "strict_bool", base::JsonErrorCode::ExpectedBool},
        {R"({"strict_vec": null})", "strict_vec", base::JsonErrorCode::ExpectedArray},
        {R"({"strict_pt": null})", "strict_pt", base::JsonErrorCode::ExpectedObject},
        {R"({"strict_frac": null})", "strict_frac", base::JsonErrorCode::ExpectedString},
        {R"({"strict_std_opt": null})", "strict_std_opt", base::JsonErrorCode::ExpectedInt},
        {R"({"strict_ranged": null})", "strict_ranged", base::JsonErrorCode::ExpectedInt},
        {R"({"strict_json": null})", "strict_json", base::JsonErrorCode::ConstraintViolated},
    };
    for (const FieldRejectCase &c : cases) {
        const base::Optional<base::usize> null_off = c.json.rfind("null");
        ASSERT_TRUE(null_off.has_value());

        auto text_res = base::from_json<jrt::PerFieldNullDoc>(c.json);
        ASSERT_FALSE(text_res.has_value()) << c.field.data();
        EXPECT_EQ(text_res.error().code, c.expected_code) << c.field.data();
        EXPECT_EQ(text_res.error().path.view(), c.field) << c.field.data();
        EXPECT_EQ(text_res.error().offset, *null_off) << c.field.data();
        if (c.expected_code == base::JsonErrorCode::ConstraintViolated) {
            EXPECT_EQ(text_res.error().detail.view(), "unexpected null") << c.field.data();
        }

        auto dom_parsed = base::parse_json(c.json);
        ASSERT_TRUE(dom_parsed.has_value());
        auto dom_res = base::from_json_dom<jrt::PerFieldNullDoc>(*dom_parsed);
        ASSERT_FALSE(dom_res.has_value()) << c.field.data();
        EXPECT_EQ(dom_res.error().code, c.expected_code) << c.field.data();
        EXPECT_EQ(dom_res.error().path.view(), c.field) << c.field.data();
        if (c.expected_code == base::JsonErrorCode::ConstraintViolated) {
            EXPECT_EQ(dom_res.error().detail.view(), "unexpected null") << c.field.data();
        }
    }
}

} // namespace
