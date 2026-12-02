// Deliberately includes ONLY <base/*.h> with ZERO C/C++ standard library
// headers and compiles under -fno-exceptions -Wall -Wextra -Wpedantic -Werror.
#include <base/base.h>
#include <base/charconv.h>
#include <base/json_reflect.h>
#include <base/reflect.h>

namespace zero_std_test {

struct ZeroStdDto {
    base::i32 count = 0;
    base::String label{};
    base::Optional<bool> flag{};
};

struct ZeroStdStrictDto {
    base::Optional<base::i32> count{};
    base::Optional<base::Json> payload{};
    base::JsonNullable<base::i32> nullable_count{};
};

struct ZeroStdFieldStrictDto {
    base::Optional<base::i32> strict_val{};
    base::Optional<base::i32> loose_val{};
};

} // namespace zero_std_test

namespace base {

template <>
struct JsonMeta<zero_std_test::ZeroStdStrictDto> {
    static constexpr auto null_policy = JsonNullPolicy::Reject;
};

template <>
struct JsonMeta<zero_std_test::ZeroStdFieldStrictDto> {
    static constexpr auto fields = json_fields(json_field(&zero_std_test::ZeroStdFieldStrictDto::strict_val, json_reject_null));
};

} // namespace base

namespace {

struct Accum {
    int total = 0;

    int add(int x) noexcept {
        total += x;
        return total;
    }
};

struct Row {
    base::String name;
    base::Vec<int> ids;
    base::Box<int> extra;
};

int g_arena_arr_dtors = 0;

struct ArenaArrObj {
    int val = 7;

    ~ArenaArrObj() noexcept { ++g_arena_arr_dtors; }
};

static_assert(base::SameAs<base::types::i32, base::i32>);
static_assert(base::SameAs<base::types::u64, base::u64>);
static_assert(base::SameAs<base::types::usize, base::usize>);
static_assert(base::SameAs<base::types::f64, base::f64>);

static_assert(base::TriviallyRelocatable<base::Box<int>>);
static_assert(base::TriviallyRelocatable<base::Optional<base::Box<int>>>);
static_assert(sizeof(base::Optional<base::Box<int>>) == sizeof(void *));
static_assert(base::TriviallyRelocatable<base::Optional<int &>>);
static_assert(sizeof(base::Optional<int &>) == sizeof(void *));
static_assert(base::TriviallyRelocatable<base::Optional<base::FnRef<int(int) noexcept>>>);
static_assert(sizeof(base::Optional<base::FnRef<int(int) noexcept>>) == 2 * sizeof(void *));
template <class T>
concept CanExplicitBool = requires(const T &x) { static_cast<bool>(x); };

static_assert(!CanExplicitBool<base::Optional<bool>>);
static_assert(!CanExplicitBool<base::Expected<bool, int>>);
static_assert(base::TriviallyRelocatable<base::Vec<int>>);
static_assert(base::TriviallyRelocatable<base::String>);
static_assert(base::TriviallyRelocatable<base::SmallVec<base::String, 4>>);
static_assert(base::TriviallyRelocatable<Row>);
static_assert(base::TriviallyRelocatable<base::Arena>);
static_assert(base::TriviallyRelocatable<base::OffsetAlloc>);
static_assert(base::TriviallyRelocatable<base::Optional<base::OffsetAlloc>>);
static_assert(sizeof(base::Optional<base::OffsetAlloc>) == 8);
static_assert(base::TriviallyRelocatable<base::OffsetAllocator>);
static_assert(base::TriviallyRelocatable<base::Json>);
static_assert(base::TriviallyRelocatable<base::JsonArray>);
static_assert(base::TriviallyRelocatable<base::JsonObject>);
static_assert(sizeof(base::Json) == 32);
static_assert(!base::is_constructible_v<base::Json, int *>);
static_assert(base::SameAs<base::MakeIndexSeq<3>, base::IndexSeq<0, 1, 2>>);
static_assert(base::CharconvInt<base::i32> && base::CharconvInt<base::u64> && !base::CharconvInt<bool> && !base::CharconvInt<char>);
static_assert(base::CharconvFloat<base::f32> && base::CharconvFloat<base::f64> && !base::CharconvFloat<base::i32>);
static_assert(base::CharconvNumber<base::i64> && base::CharconvNumber<base::f64>);

constexpr int zero_std_switch(int v) noexcept {
    switch (v & 1) {
        case 0: return 10;
        case 1: return 20;
        default: base::unreachable();
    }
}

static_assert(zero_std_switch(1) == 20);

} // namespace

int main() {
    base::StrView sv = "engrave::base";
    const base::Optional<base::usize> pos = sv.find("base");
    if (!sv.starts_with("engrave") || !pos || *pos != 9) return 1;
    if (sv.slice(0, 7) != "engrave") return 1;
    const base::Span<const char> sv_span(sv);
    if (sv_span.size() != sv.size() || sv_span[0] != 'e') return 93;

    base::Array<int, 5> arr = {5, 1, 4, 2, 3};
    base::sort(arr.begin(), arr.end());
    base::Span<const int> sp = arr;
    if (sp.front() != 1 || sp.back() != 5) return 2;
    base::Optional<int &> arr_elem = arr.get(2);
    if (!arr_elem || *arr_elem != 3 || arr.get(9).has_value()) return 94;

    base::Array<int, 5> arr2 = {5, 1, 4, 2, 3};
    base::Array<int, 5> scratch{};
    base::stable_sort(arr2.begin(), arr2.end(), scratch.begin());
    if (arr2.front() != 1 || arr2.back() != 5) return 8;

    base::Array<int, 4> arr3 = {4, 2, 3, 1};
    base::insertion_sort(arr3.begin(), arr3.end());
    if (arr3.front() != 1 || arr3.back() != 4) return 9;

    int x = 1;
    int y = 2;
    if (base::Less{}(&x, &y) == base::Less{}(&y, &x)) return 10;

    base::Optional<int> opt = 21;
    auto doubled = opt.transform([](int v) { return v * 2; });
    if (!doubled || doubled.value() != 42) return 3;
    opt = {};
    if (opt.has_value()) return 11;

    // v0.7.0 Optional<T &> & Expected<T &, E> & is_ok()/is_err()/base::err().
    int ref_target = 5;
    base::Optional<int &> opt_ref = ref_target;
    if (!opt_ref || &(*opt_ref) != &ref_target) return 70;
    *opt_ref = 7;
    if (ref_target != 7) return 71;
    opt_ref.reset();
    if (opt_ref.has_value()) return 72;

    base::Expected<int &, int> exp_ref = ref_target;
    if (!exp_ref.is_ok() || exp_ref.is_err() || &(*exp_ref) != &ref_target) return 73;
    base::Expected<int &, int> exp_ref_err = base::err(9);
    if (exp_ref_err.is_ok() || !exp_ref_err.is_err() || exp_ref_err.error() != 9) return 74;

    base::Expected<int, int> exp = 10;
    auto next = exp.and_then([](int v) { return base::Expected<int, int>(v + 5); });
    if (!next.is_ok() || next.value() != 15) return 4;

    base::Expected<void, int> vexp = base::err(7);
    if (vexp.is_ok() || !vexp.is_err() || vexp.error() != 7) return 5;

    Accum acc;
    base::FnRef<int(int) noexcept> cb(base::nontype<&Accum::add>, acc);
    if (cb(8) != 8 || cb(4) != 12) return 6;
    base::Optional<base::FnRef<int(int) noexcept>> opt_cb;
    if (opt_cb.has_value()) return 75;
    opt_cb = cb;
    if (!opt_cb || (*opt_cb)(3) != 15) return 76;

    base::ignore = x;
    int slot = 0;
    base::construct_at(&slot, 99);
    if (slot != 99) return 12;
    base::destroy_at(&slot);

    int deferred = 0;
    {
        base::Defer d([&] { deferred = 1; });
    }
    if (deferred != 1) return 7;

    // Non-null deep-const Box<T> + Box<const T> + Optional<Box<T>> + try_make_box.
    auto box = base::make_box<int>(123);
    const base::Box<int> &cbox = box;
    static_assert(base::SameAs<decltype(*cbox), const int &>);
    if (*cbox != 123) return 13;
    auto const_box = base::make_box<const int>(321);
    if (*const_box != 321) return 95;
    base::Optional<base::Box<int>> opt_box = base::try_make_box<int>(456);
    if (!opt_box || **opt_box != 456) return 77;

    base::Vec<int> vec;
    vec.push_back(10);
    vec.push_back(15);
    vec.push_back(20);
    vec.push_back(25);
    vec.retain([](int v) noexcept { return v >= 15; });
    const base::usize erased = vec.erase_if([](int v) noexcept { return v == 20; });
    if (erased != 1 || vec.size() != 2 || vec[1] != 25) return 14;
    base::Optional<int &> vec_ref = vec.get(1);
    if (!vec_ref || *vec_ref != 25 || vec.get(99).has_value()) return 78;

    base::SmallVec<int, 4> svec;
    svec.push_back(1);
    svec.push_back(2);
    if (svec.size() != 2 || svec.back() != 2) return 15;

    base::String str("hello");
    str.append(" world");
    if (str.view() != "hello world") return 16;
    base::String rep = base::String::repeated('x', 4);
    rep.append_repeated('y', 2);
    if (rep.view() != "xxxxyy") return 79;

    base::String formatted = base::format("v={} hex={:02x}", 42, 0x0a);
    if (formatted.view() != "v=42 hex=0a") return 17;
    if (base::format("{}", 0.1f).view() != "0.1") return 96;

    const base::TimePoint t0 = base::SteadyClock::now();
    base::this_thread::sleep_for(base::Duration::ms(1));
    const base::TimePoint t1 = base::SteadyClock::now();
    if (t1 < t0) return 18;

    const base::SystemTime sys_now = base::SystemClock::now();
    if (sys_now.since_unix_epoch().as_ns() <= 0) return 80;

    struct SyncState {
        bool ready = false;
    };

    base::Mutex<SyncState> mtx;
    base::CondVar cv;
    base::OnceFlag once;
    int once_count = 0;
    {
        base::Thread worker([&](base::StopToken st) noexcept {
            base::call_once(once, [&]() noexcept { ++once_count; });
            {
                auto guard = mtx.lock();
                guard->ready = true;
            }
            cv.notify_one();
            base::ignore = st.stop_possible();
        });
        auto guard = mtx.lock();
        cv.wait(guard, [](const SyncState &s) noexcept { return s.ready; });
    }
    if (!mtx.get_mut().ready || once_count != 1) return 19;

    {
        base::Mutex<void> void_mtx;
        base::CondVar stop_cv;
        base::StopSource stop_src;
        const base::StopToken tok = stop_src.get_token();
        if (!stop_src.stop_possible() || stop_src.stop_requested()) return 81;
        if (!stop_src.request_stop() || !tok.stop_requested()) return 82;
        auto vg = void_mtx.lock();
        if (stop_cv.wait(vg, tok, []() noexcept { return false; })) return 83;
    }

    int uf_accum = 0;
    base::UniqueFn<int(int) noexcept> uf = [&uf_accum](int v) noexcept {
        uf_accum += v;
        return uf_accum;
    };
    if (!uf || uf(10) != 10 || uf(5) != 15) return 20;
    base::UniqueFn<int(int) noexcept> uf2 = base::move(uf);
    if (uf || !uf2 || uf2(7) != 22) return 21;

    // Heap-allocated UniqueFn target (> 24 bytes SBO).
    struct BigCallable {
        int data[10];

        int operator()(int x) const noexcept { return data[0] + data[9] + x; }
    };

    BigCallable big{};
    big.data[0] = 3;
    big.data[9] = 4;
    base::UniqueFn<int(int) const noexcept> uf_heap = big;
    if (!uf_heap || uf_heap(5) != 12) return 22;

    // Arena, ArenaScope, single-node alloc_array, OffsetAllocator, gcd/lcm, unique, IndexSeq, unreachable.
    if (base::gcd(-48, 18) != 6 || base::lcm(12, 18) != 36) return 23;
    base::Array<int, 6> uarr = {1, 1, 2, 2, 3, 2};
    if (base::unique(uarr.begin(), uarr.end()) - uarr.begin() != 4) return 24;

    int arena_dtors = 0;

    struct ArenaObj {
        int *cnt;

        explicit ArenaObj(int *c) noexcept : cnt(c) {}

        ~ArenaObj() noexcept { ++(*cnt); }
    };

    g_arena_arr_dtors = 0;
    {
        base::Arena arena(512, 2048);
        base::ignore = arena.make<ArenaObj>(&arena_dtors);
        {
            base::ArenaScope scope(arena);
            base::ignore = arena.make<ArenaObj>(&arena_dtors);
            base::StrView s = arena.copy_str("zero-std");
            if (s != "zero-std" || s.data()[s.size()] != '\0') return 25;
            base::Span<ArenaArrObj> arr_objs = arena.alloc_array<ArenaArrObj>(3);
            if (arr_objs.size() != 3 || arr_objs[0].val != 7 || arr_objs[2].val != 7) return 84;
        }
        if (arena_dtors != 1 || g_arena_arr_dtors != 3) return 26;
        base::Span<int> zeros = arena.alloc_array<int>(4);
        if (zeros.size() != 4 || zeros[0] != 0 || zeros[3] != 0) return 27;
    }
    if (arena_dtors != 2) return 28;

    base::OffsetAllocator oa(4096, 64);
    base::Optional<base::OffsetAlloc> h1 = oa.allocate(1024);
    base::Optional<base::OffsetAlloc> h2 = oa.allocate(1024);
    if (!h1 || !h2 || oa.allocation_size(*h1) != 1024 || oa.storage_report().total_free_space != 2048) return 29;
    oa.free(*h1);
    oa.free(*h2);
    if (oa.storage_report().total_free_space != 4096) return 30;

    // UTF-8, JsonReader, JsonWriter, Json DOM under -fno-exceptions and zero std headers.
    if (!base::is_valid_utf8("ok\xC3\xA9") || base::is_valid_utf8("\xED\xA0\x80")) return 31;
    if (base::repair_utf8("a\xFF"
                          "b")
            .view() != "a\xEF\xBF\xBD"
                       "b")
        return 32;

    base::JsonWriter jw;
    jw.begin_object();
    jw.key("n");
    jw.write_int(42);
    jw.key("arr");
    jw.begin_array();
    jw.write_bool(true);
    jw.write_string("hi");
    jw.end_array();
    jw.end_object();
    if (jw.view() != "{\"n\":42,\"arr\":[true,\"hi\"]}") return 33;

    auto parsed = base::parse_json(jw.view(), {.sort_keys = true});
    if (!parsed || !parsed->is_sorted_object() || (*parsed)["n"].try_i64() != 42) return 34;
    if ((*parsed)["arr"][1].try_str() != "hi" || (*parsed)["missing"]["deep"].exists()) return 35;

    base::JsonReader jr("  [10, \"ok\"] ");
    if (!jr.begin_array()) return 36;
    bool first = true;
    int first_val = 0;
    base::String second_val;
    if (!jr.next_array_elem(first) || !jr.read_int(first_val) || first_val != 10) return 37;
    if (!jr.next_array_elem(first) || !jr.read_string(second_val) || second_val.view() != "ok") return 38;
    if (jr.next_array_elem(first) || jr.has_error() || !jr.expect_eof()) return 39;

    // Zero-copy JsonReader string/key view APIs under -fno-exceptions and zero std headers.
    {
        const base::StrView vdoc = "{\"plain\":\"zero\",\"esc\\nkey\":\"line\\t1\"}";
        base::JsonReader vr(vdoc);
        if (!vr.begin_object()) return 50;
        bool vfirst = true;
        base::StrView k{};
        base::StrView v{};
        base::usize key_start = 999;
        base::String vscratch("SENTINEL");

        if (!vr.next_object_key_view(vfirst, k, vscratch)) return 51;
        if (k != "plain" || k.data() < vdoc.data() || k.data() + k.size() > vdoc.data() + vdoc.size()) return 52;
        if (vscratch.view() != "SENTINEL") return 53;
        if (!vr.read_string_view(v, vscratch)) return 54;
        if (v != "zero" || v.data() < vdoc.data() || v.data() + v.size() > vdoc.data() + vdoc.size()) return 55;
        if (vscratch.view() != "SENTINEL") return 56;

        if (!vr.next_object_key_view_with_offset(vfirst, k, key_start, vscratch)) return 57;
        if (k != "esc\nkey" || k.data() != vscratch.data() || key_start != 17) return 58;
        if (!vr.read_string_view(v, vscratch)) return 59;
        if (v != "line\t1" || v.data() != vscratch.data()) return 60;

        if (vr.next_object_key_view_with_offset(vfirst, k, key_start, vscratch) || vr.has_error() || key_start != 0 || !vr.expect_eof()) {
            return 61;
        }
    }

    auto bad = base::parse_json("{\"a\":01}");
    if (bad || bad.error().code != base::JsonErrorCode::InvalidNumber) return 40;
    base::String diag = base::format_json_error(bad.error(), "{\"a\":01}");
    if (!diag.contains("InvalidNumber") || !diag.contains("^")) return 41;

    // reflect.h + json_reflect.h + JsonNullPolicy::Reject & json_reject_null under -fno-exceptions and zero std headers.
    auto decoded = base::from_json<zero_std_test::ZeroStdDto>("{\"count\":7,\"label\":\"ok\"}");
    if (!decoded || decoded->count != 7 || decoded->label.view() != "ok" || decoded->flag.has_value()) return 42;
    if (base::to_json(*decoded).view() != "{\"count\":7,\"label\":\"ok\"}") return 43;

    auto strict_ok = base::from_json<zero_std_test::ZeroStdStrictDto>("{\"nullable_count\":null,\"payload\":42}");
    if (!strict_ok || strict_ok->count.has_value() || !strict_ok->payload.has_value() || strict_ok->payload->try_i64() != 42 ||
        !strict_ok->nullable_count.is_null())
        return 85;
    auto strict_bad = base::from_json<zero_std_test::ZeroStdStrictDto>("{\"count\":null}");
    if (strict_bad.is_ok() || strict_bad.error().code != base::JsonErrorCode::ExpectedInt) return 86;
    auto strict_json_bad = base::from_json<zero_std_test::ZeroStdStrictDto>("{\"payload\":null}");
    if (strict_json_bad.is_ok() || strict_json_bad.error().code != base::JsonErrorCode::ConstraintViolated) return 97;

    auto field_ok = base::from_json<zero_std_test::ZeroStdFieldStrictDto>("{\"loose_val\":null}");
    if (!field_ok || field_ok->strict_val.has_value() || field_ok->loose_val.has_value()) return 87;
    auto field_bad = base::from_json<zero_std_test::ZeroStdFieldStrictDto>("{\"strict_val\":null}");
    if (field_bad.is_ok() || field_bad.error().code != base::JsonErrorCode::ExpectedInt) return 88;

    // charconv.h + formatted float to_chars + bounded format_to(Span<char>, ...) under -fno-exceptions and zero std headers.
    auto pi32 = base::from_chars<base::i32>("-42");
    auto pi64 = base::from_chars<base::i64>("ff", 16);
    auto pu64 = base::from_chars<base::u64>("18446744073709551615");
    auto pf32 = base::from_chars<base::f32>("1.5");
    auto pf64 = base::from_chars<base::f64>("-2.25e+02");
    if (!pi32 || *pi32 != -42 || !pi64 || *pi64 != 255 || !pu64 || *pu64 != ~base::u64{0}) return 44;
    if (!pf32 || *pf32 != 1.5f || !pf64 || *pf64 != -225.0) return 45;

    auto pfx_i = base::from_chars_prefix<base::i32>("123px");
    auto pfx_f = base::from_chars_prefix<base::f64>("3.5em");
    if (!pfx_i || pfx_i->value != 123 || pfx_i->rest != "px") return 46;
    if (!pfx_f || pfx_f->value != 3.5 || pfx_f->rest != "em") return 47;

    char cbuf[base::kMaxFloatChars];
    auto ti = base::to_chars(base::Span<char>(cbuf), -42);
    if (!ti || *ti != "-42") return 48;
    auto tu = base::to_chars(base::Span<char>(cbuf), base::u64{255}, 16);
    if (!tu || *tu != "ff") return 48;
    auto tf32 = base::to_chars(base::Span<char>(cbuf), 1.5f);
    if (!tf32 || *tf32 != "1.5") return 48;
    auto tf64 = base::to_chars(base::Span<char>(cbuf), -0.0);
    if (!tf64 || *tf64 != "-0") return 48;

    char fbuf[64];
    auto tfix = base::to_chars(base::Span<char>(fbuf), 3.14159, base::FloatFormat::Fixed, 2);
    if (!tfix || *tfix != "3.14") return 89;
    auto tsci = base::to_chars(base::Span<char>(fbuf), 125.0, base::FloatFormat::Scientific, 2);
    if (!tsci || *tsci != "1.25e+02") return 90;
    auto tgen = base::to_chars(base::Span<char>(fbuf), 1.5, base::FloatFormat::General, 4);
    if (!tgen || *tgen != "1.5") return 91;

    auto fspan = base::format_to(base::Span<char>(fbuf), "a={} b={:.2f}", 7, 1.5);
    if (!fspan || *fspan != "a=7 b=1.50") return 92;

    base::StrBuf csb;
    base::append_chars(csb, base::i32{-7});
    csb.push_back(',');
    base::append_chars(csb, base::u64{15}, 16);
    csb.push_back(',');
    base::append_chars(csb, 2.5f);
    csb.push_back(',');
    base::append_chars(csb, 0.25);
    if (csb.view() != "-7,f,2.5,0.25") return 49;

    return 0;
}
