// Deliberately includes ONLY <base/*.h> with ZERO C/C++ standard library
// headers and compiles under -fno-exceptions -Wall -Wextra -Wpedantic -Werror.
#include <base/base.h>
#include <base/charconv.h>
#include <base/json_reflect.h>
#include <base/reflect.h>

namespace {

struct ZeroStdDto {
    base::i32 count = 0;
    base::String label{};
    base::Optional<bool> flag{};
};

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

static_assert(base::TriviallyRelocatable<base::Box<int>>);
static_assert(base::TriviallyRelocatable<base::Vec<int>>);
static_assert(base::TriviallyRelocatable<base::String>);
static_assert(base::TriviallyRelocatable<base::SmallVec<base::String, 4>>);
static_assert(base::TriviallyRelocatable<Row>);
static_assert(base::TriviallyRelocatable<base::Arena>);
static_assert(base::TriviallyRelocatable<base::OffsetAlloc>);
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
    if (!sv.starts_with("engrave") || sv.find("base") != 9) return 1;

    base::Array<int, 5> arr = {5, 1, 4, 2, 3};
    base::sort(arr.begin(), arr.end());
    base::Span<const int> sp = arr;
    if (sp.front() != 1 || sp.back() != 5) return 2;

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

    base::Expected<int, int> exp = 10;
    auto next = exp.and_then([](int v) { return base::Expected<int, int>(v + 5); });
    if (!next || next.value() != 15) return 4;

    base::Expected<void, int> vexp(base::Unexpected(7));
    if (vexp || vexp.error() != 7) return 5;

    Accum acc;
    base::FnRef<int(int) noexcept> cb(base::nontype<&Accum::add>, acc);
    if (cb(8) != 8 || cb(4) != 12) return 6;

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

    // Tier-2 smoke checks: alloc, Box, Vec, SmallVec, String, fmt, time, sync, thread.
    auto box = base::make_box<int>(123);
    if (!box || *box != 123) return 13;

    base::Vec<int> vec;
    vec.push_back(10);
    vec.push_back(20);
    if (vec.size() != 2 || vec[1] != 20) return 14;

    base::SmallVec<int, 4> svec;
    svec.push_back(1);
    svec.push_back(2);
    if (svec.size() != 2 || svec.back() != 2) return 15;

    base::String str("hello");
    str.append(" world");
    if (str.view() != "hello world") return 16;

    base::String formatted = base::format("v={} hex={:02x}", 42, 0x0a);
    if (formatted.view() != "v=42 hex=0a") return 17;

    const base::TimePoint t0 = base::SteadyClock::now();
    base::this_thread::sleep_for(base::Duration::ms(1));
    const base::TimePoint t1 = base::SteadyClock::now();
    if (t1 < t0) return 18;

    base::Mutex mtx;
    base::CondVar cv;
    bool ready = false;
    base::OnceFlag once;
    int once_count = 0;
    {
        base::Thread worker([&](base::StopToken st) noexcept {
            base::call_once(once, [&]() noexcept { ++once_count; });
            {
                base::LockGuard lock(mtx);
                ready = true;
            }
            cv.notify_one();
            base::ignore = st.stop_possible();
        });
        base::UniqueLock lock(mtx);
        cv.wait(lock, [&]() noexcept { return ready; });
    }
    if (!ready || once_count != 1) return 19;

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

    // v0.3.0 smoke checks: Arena, ArenaScope, OffsetAllocator, gcd/lcm, unique, IndexSeq, unreachable.
    if (base::gcd(-48, 18) != 6 || base::lcm(12, 18) != 36) return 23;
    base::Array<int, 6> uarr = {1, 1, 2, 2, 3, 2};
    if (base::unique(uarr.begin(), uarr.end()) - uarr.begin() != 4) return 24;

    int arena_dtors = 0;

    struct ArenaObj {
        int *cnt;

        explicit ArenaObj(int *c) noexcept : cnt(c) {}

        ~ArenaObj() noexcept { ++(*cnt); }
    };

    {
        base::Arena arena(512, 2048);
        base::ignore = arena.make<ArenaObj>(&arena_dtors);
        {
            base::ArenaScope scope(arena);
            base::ignore = arena.make<ArenaObj>(&arena_dtors);
            base::StrView s = arena.copy_str("zero-std");
            if (s != "zero-std" || s.data()[s.size()] != '\0') return 25;
        }
        if (arena_dtors != 1) return 26;
        base::Span<int> zeros = arena.alloc_array<int>(4);
        if (zeros.size() != 4 || zeros[0] != 0 || zeros[3] != 0) return 27;
    }
    if (arena_dtors != 2) return 28;

    base::OffsetAllocator oa(4096, 64);
    base::OffsetAlloc h1 = oa.allocate(1024);
    base::OffsetAlloc h2 = oa.allocate(1024);
    if (!h1 || !h2 || oa.allocation_size(h1) != 1024 || oa.storage_report().total_free_space != 2048) return 29;
    oa.free(h1);
    oa.free(h2);
    if (oa.storage_report().total_free_space != 4096) return 30;

    // v0.4.0 smoke checks: UTF-8, JsonReader, JsonWriter, Json DOM under -fno-exceptions and zero std headers.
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

    // v0.6.1 smoke checks: zero-copy JsonReader string/key view APIs under -fno-exceptions and zero std headers.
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

    // v0.5.0 smoke checks: reflect.h + json_reflect.h under -fno-exceptions and zero std headers.
    auto decoded = base::from_json<ZeroStdDto>("{\"count\":7,\"label\":\"ok\"}");
    if (!decoded || decoded->count != 7 || decoded->label.view() != "ok" || decoded->flag.has_value()) return 42;
    if (base::to_json(*decoded).view() != "{\"count\":7,\"label\":\"ok\"}") return 43;

    // v0.6.0 smoke checks: charconv.h under -fno-exceptions and zero std headers.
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
