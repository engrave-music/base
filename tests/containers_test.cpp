#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/small_vec.h>
#include <loia/string.h>
#include <loia/vec.h>

namespace {

// Sentinel that IS trivially relocatable via intrusive opt-in, tracking copies/moves/dtors.
struct RelocSentinel {
    using trivially_relocatable_self = RelocSentinel;

    static inline int copies = 0;
    static inline int moves = 0;
    static inline int dtors = 0;

    static void reset() {
        copies = 0;
        moves = 0;
        dtors = 0;
    }

    int value = 0;

    explicit RelocSentinel(int v = 0) noexcept : value(v) {}

    RelocSentinel(const RelocSentinel &o) noexcept : value(o.value) { ++copies; }

    RelocSentinel &operator=(const RelocSentinel &o) noexcept {
        value = o.value;
        ++copies;
        return *this;
    }

    RelocSentinel(RelocSentinel &&o) noexcept : value(o.value) {
        o.value = -1;
        ++moves;
    }

    RelocSentinel &operator=(RelocSentinel &&o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~RelocSentinel() noexcept { ++dtors; }
};

// Self-referential type that is NOT trivially relocatable (stores pointer to its own member).
struct SelfRef {
    static inline int moves = 0;
    static inline int dtors = 0;

    static void reset() {
        moves = 0;
        dtors = 0;
    }

    int value = 0;
    int *self = nullptr;

    explicit SelfRef(int v = 0) noexcept : value(v), self(&value) {}

    SelfRef(const SelfRef &o) noexcept : value(o.value), self(&value) {}

    SelfRef &operator=(const SelfRef &o) noexcept {
        value = o.value;
        self = &value;
        return *this;
    }

    SelfRef(SelfRef &&o) noexcept : value(o.value), self(&value) {
        o.value = -1;
        ++moves;
    }

    SelfRef &operator=(SelfRef &&o) noexcept {
        value = o.value;
        self = &value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~SelfRef() noexcept {
        EXPECT_EQ(self, &value);
        ++dtors;
    }

    [[nodiscard]] bool valid() const noexcept { return self == &value; }
};

struct alignas(64) Aligned64 {
    loia::u64 data[8]{};

    explicit Aligned64(loia::u64 v = 0) noexcept {
        for (int i = 0; i < 8; ++i) data[i] = v + static_cast<loia::u64>(i);
    }
};

struct NonTrivialCopyItem {
    loia::String label;
    int tag = 0;

    NonTrivialCopyItem(loia::StrView s, int t) : label(s), tag(t) {}
};

// Static layout & relocation trait assertions.
static_assert(sizeof(loia::Vec<int>) == 24);
static_assert(sizeof(loia::Vec<SelfRef>) == 24);
static_assert(sizeof(loia::String) == 24);

static_assert(loia::TriviallyRelocatable<RelocSentinel>);
static_assert(!loia::TriviallyRelocatable<SelfRef>);
static_assert(loia::TriviallyRelocatable<loia::Vec<int>>);
static_assert(loia::TriviallyRelocatable<loia::Vec<SelfRef>>);
static_assert(loia::TriviallyRelocatable<loia::String>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<int, 4>>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<loia::String, 4>>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<RelocSentinel, 4>>);
static_assert(!loia::TriviallyRelocatable<loia::SmallVec<SelfRef, 4>>);
static_assert(loia::TriviallyRelocatable<loia::Vec<loia::Box<int>>>);
static_assert(!loia::Copyable<loia::Vec<loia::Box<int>>>);
static_assert(!loia::Copyable<loia::SmallVec<loia::Box<int>, 4>>);
static_assert(!loia::is_constructible_v<loia::String, loia::nullptr_t>);

// Constexpr empty default construction and destruction (required for <loia/reflect.h> exemplar DTOs),
// plus short-literal constexpr String member defaults.
struct ConstexprDto {
    loia::String s;
    loia::String fmt = "mscz";
    loia::String max_sso = "01234567890123456789012";
    loia::Vec<int> v;
    loia::SmallVec<int, 4> sv;
    loia::Optional<loia::String> o;
};

inline constexpr ConstexprDto k_constexpr_dto_exemplar{};
static_assert(k_constexpr_dto_exemplar.s.empty());
static_assert(!k_constexpr_dto_exemplar.s.is_long());
static_assert(k_constexpr_dto_exemplar.s.size() == 0);
static_assert(k_constexpr_dto_exemplar.fmt == "mscz");
static_assert(!k_constexpr_dto_exemplar.fmt.is_long());
static_assert(k_constexpr_dto_exemplar.fmt.size() == 4);
static_assert(k_constexpr_dto_exemplar.max_sso == "01234567890123456789012");
static_assert(!k_constexpr_dto_exemplar.max_sso.is_long());
static_assert(k_constexpr_dto_exemplar.max_sso.size() == 23);
static_assert(k_constexpr_dto_exemplar.v.empty());
static_assert(k_constexpr_dto_exemplar.v.size() == 0);
static_assert(k_constexpr_dto_exemplar.sv.empty());
static_assert(!k_constexpr_dto_exemplar.sv.is_heap());
static_assert(k_constexpr_dto_exemplar.sv.size() == 0);
static_assert(!k_constexpr_dto_exemplar.o.has_value());

// Ambiguous (count, val) constructors are deleted in favor of Vec::filled / SmallVec::filled / String::repeated.
static_assert(!loia::is_constructible_v<loia::Vec<int>, loia::usize, const int &>);
static_assert(!loia::is_constructible_v<loia::SmallVec<int, 4>, loia::usize, const int &>);
static_assert(!loia::is_constructible_v<loia::String, loia::usize, char>);

template <class T>
concept HasNpos = requires { T::npos; };

static_assert(!HasNpos<loia::String>);

template <class S>
concept HasCountCharAppend = requires(S &s) { s.append(loia::usize(3), 'x'); };

template <class S>
concept HasCountCharAssign = requires(S &s) { s.assign(loia::usize(3), 'x'); };

static_assert(!HasCountCharAppend<loia::String>);
static_assert(!HasCountCharAssign<loia::String>);

// Copy-constructible but non-copy-assignable element type (const member).
struct ConstMemberElem {
    const int x;

    explicit ConstMemberElem(int v) noexcept : x(v) {}
};

static_assert(loia::is_copy_constructible_v<ConstMemberElem>);
static_assert(!loia::is_copy_assignable_v<ConstMemberElem>);
static_assert(loia::is_copy_constructible_v<loia::Vec<ConstMemberElem>>);
static_assert(loia::is_copy_assignable_v<loia::Vec<ConstMemberElem>>);
static_assert(loia::is_copy_constructible_v<loia::SmallVec<ConstMemberElem, 4>>);
static_assert(loia::is_copy_assignable_v<loia::SmallVec<ConstMemberElem, 4>>);

TEST(VecTest, BasicGrowthAndOperations) {
    loia::Vec<int> v;
    EXPECT_TRUE(v.empty());
    EXPECT_EQ(v.size(), 0u);
    EXPECT_EQ(v.capacity(), 0u);
    EXPECT_FALSE(v.get(0).has_value());

    v.push_back(10);
    EXPECT_EQ(v.size(), 1u);
    EXPECT_EQ(v.capacity(), 8u); // sizeof(int) <= 8 initial jump to 8
    EXPECT_EQ(v[0], 10);
    static_assert(loia::SameAs<decltype(v.get(0)), loia::Optional<int &>>);
    ASSERT_TRUE(v.get(0).has_value());
    EXPECT_EQ(*v.get(0), 10);
    *v.get(0) = 15;
    EXPECT_EQ(v[0], 15);
    *v.get(0) = 10;
    const loia::Vec<int> &cv = v;
    static_assert(loia::SameAs<decltype(cv.get(0)), loia::Optional<const int &>>);
    ASSERT_TRUE(cv.get(0).has_value());
    EXPECT_EQ(*cv.get(0), 10);
    EXPECT_FALSE(v.get(1).has_value());
    EXPECT_EQ(v.span().size(), 1u);
    EXPECT_EQ(cv.span().size(), 1u);
    loia::Span<int> implicit_sp = v;
    loia::Span<const int> implicit_csp = cv;
    EXPECT_EQ(implicit_sp[0], 10);
    EXPECT_EQ(implicit_csp[0], 10);

    for (int i = 1; i < 9; ++i) {
        v.push_back(10 + i);
    }
    EXPECT_EQ(v.size(), 9u);
    EXPECT_EQ(v.capacity(), 12u); // 1.5x growth: 8 -> 12
    EXPECT_EQ(v.front(), 10);
    EXPECT_EQ(v.back(), 18);

    v.pop_back();
    EXPECT_EQ(v.size(), 8u);
    EXPECT_EQ(v.back(), 17);

    v.swap_remove(1);
    EXPECT_EQ(v.size(), 7u);
    EXPECT_EQ(v[1], 17);

    v.shrink_to_fit();
    EXPECT_EQ(v.capacity(), 7u);

    loia::Vec<int> copy = v;
    EXPECT_EQ(copy, v);
    copy[0] = 999;
    EXPECT_NE(copy, v);
    EXPECT_LT(v, copy);
    EXPECT_GT(copy, v);

    loia::Vec<int> moved = loia::move(copy);
    EXPECT_TRUE(copy.empty());
    EXPECT_EQ(copy.data(), nullptr);
    EXPECT_EQ(moved[0], 999);
}

TEST(VecTest, FactoriesRangesResizeAndEraseInsert) {
    auto v = loia::Vec<int>::of(1, 2, 3, 4);
    EXPECT_EQ(v.size(), 4u);
    EXPECT_EQ(v[0], 1);
    EXPECT_EQ(v[3], 4);

    auto empty_vec = loia::Vec<int>::of();
    EXPECT_TRUE(empty_vec.empty());
    auto empty_sv = loia::SmallVec<int, 4>::of();
    EXPECT_TRUE(empty_sv.empty());
    EXPECT_FALSE(empty_sv.is_heap());

    // Pointer-to-data-member default construction must value-initialize to nullptr (not zero bytes / offset 0).
    struct PtmHost {
        int a;
        int b;
    };

    loia::Vec<int PtmHost::*> ptm_vec(4);
    for (auto pm : ptm_vec) {
        EXPECT_EQ(pm, nullptr);
    }
    loia::SmallVec<int PtmHost::*, 2> ptm_sv(4);
    for (auto pm : ptm_sv) {
        EXPECT_EQ(pm, nullptr);
    }

    // Copy-constructible non-copy-assignable elements work in Vec and SmallVec.
    loia::Vec<ConstMemberElem> cm_vec;
    cm_vec.emplace_back(11);
    cm_vec.emplace_back(22);
    loia::Vec<ConstMemberElem> cm_copy = cm_vec;
    loia::Vec<ConstMemberElem> cm_assigned;
    cm_assigned = cm_copy;
    ASSERT_EQ(cm_assigned.size(), 2u);
    EXPECT_EQ(cm_assigned[0].x, 11);
    EXPECT_EQ(cm_assigned[1].x, 22);

    loia::SmallVec<ConstMemberElem, 2> cm_sv;
    cm_sv.emplace_back(33);
    cm_sv.emplace_back(44);
    cm_sv.emplace_back(55);
    loia::SmallVec<ConstMemberElem, 2> cm_sv_copy = cm_sv;
    loia::SmallVec<ConstMemberElem, 2> cm_sv_assigned;
    cm_sv_assigned = cm_sv_copy;
    ASSERT_EQ(cm_sv_assigned.size(), 3u);
    EXPECT_EQ(cm_sv_assigned[0].x, 33);
    EXPECT_EQ(cm_sv_assigned[2].x, 55);

    auto filled = loia::Vec<int>::filled(3, 7);
    EXPECT_EQ(filled, loia::Vec<int>::of(7, 7, 7));

    auto sv_filled_empty = loia::SmallVec<int, 4>::filled(0, 9);
    EXPECT_TRUE(sv_filled_empty.empty());
    EXPECT_FALSE(sv_filled_empty.is_heap());
    auto sv_filled_inline = loia::SmallVec<int, 4>::filled(3, 7);
    EXPECT_FALSE(sv_filled_inline.is_heap());
    EXPECT_EQ(sv_filled_inline, (loia::SmallVec<int, 4>::of(7, 7, 7)));
    auto sv_filled_heap = loia::SmallVec<int, 4>::filled(6, 5);
    EXPECT_TRUE(sv_filled_heap.is_heap());
    ASSERT_EQ(sv_filled_heap.size(), 6u);
    EXPECT_EQ(sv_filled_heap[5], 5);

    // SmallVec::get returns Optional<T&> / Optional<const T&>, plus span() & implicit Span conversion.
    static_assert(loia::SameAs<decltype(sv_filled_inline.get(0)), loia::Optional<int &>>);
    ASSERT_TRUE(sv_filled_inline.get(1).has_value());
    *sv_filled_inline.get(1) = 42;
    EXPECT_EQ(sv_filled_inline[1], 42);
    EXPECT_FALSE(sv_filled_inline.get(3).has_value());
    const auto &csv = sv_filled_inline;
    static_assert(loia::SameAs<decltype(csv.get(0)), loia::Optional<const int &>>);
    EXPECT_EQ(*csv.get(1), 42);
    loia::Span<int> sv_sp = sv_filled_inline;
    loia::Span<const int> sv_csp = csv;
    EXPECT_EQ(sv_filled_inline.span().size(), 3u);
    EXPECT_EQ(sv_sp[1], 42);
    EXPECT_EQ(sv_csp[1], 42);

    int raw[] = {5, 6, 7};
    auto from_sp = loia::Vec<int>::from_span(loia::Span<const int>(raw));
    EXPECT_EQ(from_sp, loia::Vec<int>::of(5, 6, 7));

    loia::Vec<int> sized(4);
    EXPECT_EQ(sized, loia::Vec<int>::of(0, 0, 0, 0));

    v.insert(v.begin() + 2, 99);
    EXPECT_EQ(v, loia::Vec<int>::of(1, 2, 99, 3, 4));

    auto *after_erase = v.erase(v.begin() + 2);
    EXPECT_EQ(*after_erase, 3);
    EXPECT_EQ(v, loia::Vec<int>::of(1, 2, 3, 4));

    v.erase(v.begin() + 1, v.begin() + 3);
    EXPECT_EQ(v, loia::Vec<int>::of(1, 4));

    v.resize(5, 8);
    EXPECT_EQ(v, loia::Vec<int>::of(1, 4, 8, 8, 8));

    v.resize_for_overwrite(7);
    v[5] = 11;
    v[6] = 12;
    EXPECT_EQ(v.size(), 7u);
    EXPECT_EQ(v[6], 12);

    v.assign(raw, raw + 3);
    EXPECT_EQ(v, loia::Vec<int>::of(5, 6, 7));
}

TEST(VecTest, TriviallyRelocatableZeroMoveCtors) {
    RelocSentinel::reset();
    {
        loia::Vec<RelocSentinel> v;
        for (int i = 0; i < 64; ++i) {
            v.emplace_back(i);
        }
        // Multiple reallocations happened (0 -> 8 -> 12 -> 18 -> 27 -> 40 -> 60 -> 90).
        EXPECT_EQ(RelocSentinel::moves, 0);
        EXPECT_EQ(RelocSentinel::copies, 0);
        EXPECT_EQ(RelocSentinel::dtors, 0);

        v.insert(v.begin() + 5, RelocSentinel(999));
        // Only the temporary argument moved into slot; shifting 59 tail elements used memmove (0 moves).
        EXPECT_EQ(RelocSentinel::moves, 1);
        EXPECT_EQ(v[5].value, 999);
        EXPECT_EQ(v[6].value, 5);

        const int moves_before_erase = RelocSentinel::moves;
        v.erase(v.begin() + 5);
        EXPECT_EQ(RelocSentinel::moves, moves_before_erase);
        EXPECT_EQ(v[5].value, 5);

        v.erase(v.begin() + 10, v.begin() + 25);
        EXPECT_EQ(RelocSentinel::moves, moves_before_erase);
        EXPECT_EQ(v.size(), 49u);

        v.swap_remove(2);
        EXPECT_EQ(RelocSentinel::moves, moves_before_erase);
        EXPECT_EQ(v[2].value, 63);
    }
    EXPECT_EQ(RelocSentinel::dtors, 66); // 64 emplaced + 1 temporary + 1 move-constructed slot
}

TEST(VecTest, SelfRefNonRelocatableInvokesMoveAndDtor) {
    SelfRef::reset();
    {
        loia::Vec<SelfRef> v;
        for (int i = 0; i < 32; ++i) {
            v.emplace_back(i);
        }
        EXPECT_GT(SelfRef::moves, 0);
        EXPECT_EQ(SelfRef::moves, SelfRef::dtors);
        for (int i = 0; i < 32; ++i) {
            EXPECT_TRUE(v[static_cast<loia::usize>(i)].valid());
            EXPECT_EQ(v[static_cast<loia::usize>(i)].value, i);
        }

        const int moves_before = SelfRef::moves;
        v.erase(v.begin() + 3);
        EXPECT_GT(SelfRef::moves, moves_before);
        for (const auto &item : v) {
            EXPECT_TRUE(item.valid());
        }

        v.insert(v.begin() + 1, SelfRef(777));
        EXPECT_EQ(v[1].value, 777);
        for (const auto &item : v) {
            EXPECT_TRUE(item.valid());
        }
    }
    // Destructor assertions inside ~SelfRef also verified every element's self pointer.
    EXPECT_GT(SelfRef::dtors, 32);
}

TEST(VecTest, AliasingSafetyAcrossRealloc) {
    loia::Vec<loia::String> v;
    v.reserve_exact(2);
    v.emplace_back("alpha-long-heap-string-exceeding-23-bytes");
    v.emplace_back("beta");
    // Triggers realloc while referencing v[0].
    v.push_back(v[0]);
    EXPECT_EQ(v.size(), 3u);
    EXPECT_EQ(v[0], "alpha-long-heap-string-exceeding-23-bytes");
    EXPECT_EQ(v[2], "alpha-long-heap-string-exceeding-23-bytes");

    // Triggers realloc while emplacing from a view into v[1]'s inline SSO buffer.
    v.shrink_to_fit();
    v.emplace_back(v[1].view());
    EXPECT_EQ(v[3], "beta");

    // Triggers realloc on insert referencing v[0].
    v.shrink_to_fit();
    v.insert(v.begin() + 1, v[0]);
    EXPECT_EQ(v[1], "alpha-long-heap-string-exceeding-23-bytes");

    // In-place insert (no realloc) referencing shifted tail element.
    v.reserve(v.size() + 4);
    v.insert(v.begin(), v[2]);
    EXPECT_EQ(v[0], "beta");

    // Self append_range across realloc.
    v.shrink_to_fit();
    const loia::usize prev_size = v.size();
    v.append_range(v.as_span());
    EXPECT_EQ(v.size(), prev_size * 2);
    for (loia::usize i = 0; i < prev_size; ++i) {
        EXPECT_EQ(v[i], v[i + prev_size]);
    }

    // Self subrange assign.
    v.assign(v.as_span().subspan(1, 2));
    EXPECT_EQ(v.size(), 2u);
    EXPECT_EQ(v[0], "alpha-long-heap-string-exceeding-23-bytes");
    EXPECT_EQ(v[1], "alpha-long-heap-string-exceeding-23-bytes");

    // Emplace from member of element inside vector across realloc.
    loia::Vec<NonTrivialCopyItem> items;
    items.reserve_exact(1);
    items.emplace_back("hello-from-element", 1);
    items.emplace_back(items[0].label.view(), 2);
    EXPECT_EQ(items[1].label, "hello-from-element");
    EXPECT_EQ(items[1].tag, 2);
}

TEST(VecTest, MoveOnlyAndOverAlignedAndTryReserve) {
    loia::Vec<loia::Box<int>> boxes;
    for (int i = 0; i < 20; ++i) {
        boxes.push_back(loia::make_box<int>(i * 3));
    }
    EXPECT_EQ(boxes.size(), 20u);
    EXPECT_EQ(*boxes[19], 57);
    boxes.insert(boxes.begin(), loia::make_box<int>(999));
    EXPECT_EQ(*boxes[0], 999);
    boxes.erase(boxes.begin() + 1);
    EXPECT_EQ(*boxes[1], 3);
    boxes.swap_remove(0);
    EXPECT_EQ(*boxes[0], 57);

    loia::Vec<Aligned64> aligned;
    for (loia::u64 i = 0; i < 20; ++i) {
        aligned.emplace_back(i);
        EXPECT_EQ(reinterpret_cast<loia::uptr>(aligned.data()) % 64u, 0u);
    }
    EXPECT_EQ(aligned[19].data[7], 26u);

    loia::Vec<int> v;
    EXPECT_TRUE(v.try_reserve(16));
    EXPECT_GE(v.capacity(), 16u);
    EXPECT_FALSE(v.try_reserve(loia::Vec<int>::max_size() + 1));
    EXPECT_FALSE(v.try_reserve_exact(loia::Vec<int>::max_size() + 1));
}

TEST(SmallVecTest, InlineToHeapAndShrink) {
    loia::SmallVec<int, 4> sv;
    EXPECT_FALSE(sv.is_heap());
    EXPECT_EQ(sv.capacity(), 4u);

    for (int i = 0; i < 4; ++i) {
        sv.push_back(i * 10);
    }
    EXPECT_FALSE(sv.is_heap());
    EXPECT_EQ(sv.size(), 4u);

    sv.push_back(40);
    EXPECT_TRUE(sv.is_heap());
    EXPECT_EQ(sv.size(), 5u);
    EXPECT_GE(sv.capacity(), 6u);
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(sv[static_cast<loia::usize>(i)], i * 10);
    }

    sv.pop_back();
    sv.pop_back();
    sv.shrink_to_fit();
    EXPECT_FALSE(sv.is_heap());
    EXPECT_EQ(sv.capacity(), 4u);
    EXPECT_EQ(sv.size(), 3u);
    EXPECT_EQ(sv[2], 20);
}

TEST(SmallVecTest, RelocAndSelfRefAndAliasingAndSwap) {
    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 4> sv;
        for (int i = 0; i < 20; ++i) {
            sv.emplace_back(i);
        }
        EXPECT_EQ(RelocSentinel::moves, 0);
        sv.erase(sv.begin() + 2);
        EXPECT_EQ(RelocSentinel::moves, 0);
        sv.swap_remove(0);
        EXPECT_EQ(RelocSentinel::moves, 0);

        loia::SmallVec<RelocSentinel, 4> moved = loia::move(sv);
        EXPECT_EQ(RelocSentinel::moves, 0);
        EXPECT_FALSE(sv.is_heap());
        EXPECT_TRUE(sv.empty());
        EXPECT_EQ(moved.size(), 18u);
    }

    SelfRef::reset();
    {
        loia::SmallVec<SelfRef, 4> a;
        a.emplace_back(1);
        a.emplace_back(2);
        loia::SmallVec<SelfRef, 4> b = loia::move(a); // inline -> inline move
        EXPECT_GT(SelfRef::moves, 0);
        EXPECT_TRUE(a.empty());
        EXPECT_EQ(b.size(), 2u);
        EXPECT_TRUE(b[0].valid());
        EXPECT_TRUE(b[1].valid());

        for (int i = 3; i <= 10; ++i) {
            b.emplace_back(i); // inline -> heap -> heap grow
        }
        for (const auto &item : b) {
            EXPECT_TRUE(item.valid());
        }

        // Swap heap vs inline.
        a.emplace_back(99);
        loia::swap(a, b);
        EXPECT_TRUE(a.is_heap());
        EXPECT_FALSE(b.is_heap());
        EXPECT_EQ(b.size(), 1u);
        EXPECT_EQ(b[0].value, 99);
        EXPECT_TRUE(b[0].valid());
        EXPECT_EQ(a.size(), 10u);
        for (const auto &item : a) {
            EXPECT_TRUE(item.valid());
        }
    }

    // Aliasing on inline -> heap spill!
    loia::SmallVec<loia::String, 2> svec;
    svec.emplace_back("inline-string-0-that-exceeds-23-bytes");
    svec.emplace_back("s1");
    svec.push_back(svec[0]); // spills from inline to heap while referencing svec[0]
    EXPECT_TRUE(svec.is_heap());
    EXPECT_EQ(svec[0], "inline-string-0-that-exceeds-23-bytes");
    EXPECT_EQ(svec[2], "inline-string-0-that-exceeds-23-bytes");

    svec.append_range(svec.as_span());
    EXPECT_EQ(svec.size(), 6u);
    EXPECT_EQ(svec[3], svec[0]);

    // Over-aligned SmallVec.
    loia::SmallVec<Aligned64, 2> aligned;
    aligned.emplace_back(1);
    aligned.emplace_back(2);
    EXPECT_EQ(reinterpret_cast<loia::uptr>(aligned.data()) % 64u, 0u);
    aligned.emplace_back(3);
    EXPECT_TRUE(aligned.is_heap());
    EXPECT_EQ(reinterpret_cast<loia::uptr>(aligned.data()) % 64u, 0u);
    EXPECT_EQ(aligned[2].data[0], 3u);

    // Move-only SmallVec.
    loia::SmallVec<loia::Box<int>, 2> boxes;
    boxes.push_back(loia::make_box<int>(10));
    boxes.push_back(loia::make_box<int>(20));
    boxes.push_back(loia::make_box<int>(30));
    EXPECT_EQ(*boxes[2], 30);
}

TEST(VecTest, RetainAndEraseIf) {
    // Empty and no-match fast path.
    loia::Vec<int> v;
    EXPECT_EQ(v.erase_if([](int x) { return x > 0; }), 0u);
    v.retain([](int x) { return x > 0; });
    EXPECT_TRUE(v.empty());

    v = loia::Vec<int>::of(1, 2, 3, 4, 5, 6, 7, 8);
    EXPECT_EQ(v.erase_if([](int x) { return x > 100; }), 0u);
    EXPECT_EQ(v.size(), 8u);

    EXPECT_EQ(v.erase_if([](int x) { return (x & 1) == 0; }), 4u);
    EXPECT_EQ(v, loia::Vec<int>::of(1, 3, 5, 7));

    v.retain([](int x) { return x >= 3 && x <= 5; });
    EXPECT_EQ(v, loia::Vec<int>::of(3, 5));

    v.retain([](int) { return false; });
    EXPECT_TRUE(v.empty());

    // Non-trivially-copyable RelocSentinel uses C++23 lifetime-preserving move-assignment (zero copies).
    RelocSentinel::reset();
    {
        loia::Vec<RelocSentinel> rv;
        for (int i = 0; i < 10; ++i) rv.emplace_back(i);
        EXPECT_EQ(rv.erase_if([](const RelocSentinel &r) { return r.value % 3 == 0; }), 4u); // 0, 3, 6, 9
        EXPECT_EQ(RelocSentinel::copies, 0);
        EXPECT_EQ(RelocSentinel::dtors, 4);
        ASSERT_EQ(rv.size(), 6u);
        EXPECT_EQ(rv[0].value, 1);
        EXPECT_EQ(rv[5].value, 8);

        rv.retain([](const RelocSentinel &r) { return r.value > 5; }); // keeps 7, 8
        EXPECT_EQ(RelocSentinel::copies, 0);
        EXPECT_EQ(RelocSentinel::dtors, 8);
        ASSERT_EQ(rv.size(), 2u);
        EXPECT_EQ(rv[0].value, 7);
        EXPECT_EQ(rv[1].value, 8);
    }
    EXPECT_EQ(RelocSentinel::dtors, 10);

    // Move-only Box<int> works cleanly for both erase_if and retain.
    loia::Vec<loia::Box<int>> boxes;
    for (int i = 0; i < 6; ++i) boxes.push_back(loia::make_box<int>(i));
    EXPECT_EQ(boxes.erase_if([](const loia::Box<int> &b) { return *b < 2 || *b == 4; }), 3u);
    ASSERT_EQ(boxes.size(), 3u);
    EXPECT_EQ(*boxes[0], 2);
    EXPECT_EQ(*boxes[1], 3);
    EXPECT_EQ(*boxes[2], 5);
    boxes.retain([](const loia::Box<int> &b) { return *b != 3; });
    ASSERT_EQ(boxes.size(), 2u);
    EXPECT_EQ(*boxes[0], 2);
    EXPECT_EQ(*boxes[1], 5);

    // Non-trivially-copyable, non-move-assignable type uses placement move-construct + destroy_at.
    struct MoveOnlyConstMember {
        const int x;

        explicit MoveOnlyConstMember(int v) noexcept : x(v) {}

        MoveOnlyConstMember(MoveOnlyConstMember &&o) noexcept : x(o.x) {}

        MoveOnlyConstMember &operator=(MoveOnlyConstMember &&) = delete;

        ~MoveOnlyConstMember() noexcept {}
    };

    static_assert(!loia::is_trivially_copyable_v<MoveOnlyConstMember>);
    static_assert(!loia::is_move_assignable_v<MoveOnlyConstMember>);
    loia::Vec<MoveOnlyConstMember> moc;
    for (int i = 0; i < 5; ++i) moc.emplace_back(i);
    EXPECT_EQ(moc.erase_if([](const MoveOnlyConstMember &m) { return (m.x & 1) == 0; }), 3u);
    ASSERT_EQ(moc.size(), 2u);
    EXPECT_EQ(moc[0].x, 1);
    EXPECT_EQ(moc[1].x, 3);

    // Non-trivially-relocatable SelfRef uses move-assign + destroy tail and preserves self pointers.
    SelfRef::reset();
    {
        loia::Vec<SelfRef> sr;
        for (int i = 0; i < 8; ++i) sr.emplace_back(i);
        const int moves_before = SelfRef::moves;
        EXPECT_EQ(sr.erase_if([](const SelfRef &s) { return s.value % 2 == 1; }), 4u);
        EXPECT_GT(SelfRef::moves, moves_before);
        ASSERT_EQ(sr.size(), 4u);
        for (loia::usize i = 0; i < sr.size(); ++i) {
            EXPECT_TRUE(sr[i].valid());
            EXPECT_EQ(sr[i].value, static_cast<int>(i * 2));
        }
        sr.retain([](const SelfRef &s) { return s.value == 0 || s.value == 6; });
        ASSERT_EQ(sr.size(), 2u);
        EXPECT_TRUE(sr[0].valid());
        EXPECT_TRUE(sr[1].valid());
        EXPECT_EQ(sr[0].value, 0);
        EXPECT_EQ(sr[1].value, 6);
    }
}

TEST(SmallVecTest, RetainAndEraseIf) {
    // Inline storage.
    loia::SmallVec<int, 4> sv = loia::SmallVec<int, 4>::of(10, 20, 30, 40);
    ASSERT_FALSE(sv.is_heap());
    EXPECT_EQ(sv.erase_if([](int x) { return x == 20 || x == 40; }), 2u);
    EXPECT_EQ(sv, (loia::SmallVec<int, 4>::of(10, 30)));
    sv.retain([](int x) { return x == 30; });
    EXPECT_EQ(sv, (loia::SmallVec<int, 4>::of(30)));

    // Heap storage with non-trivially-copyable RelocSentinel (zero copies, exact dtors).
    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 2> rsv;
        for (int i = 0; i < 8; ++i) rsv.emplace_back(i);
        ASSERT_TRUE(rsv.is_heap());
        EXPECT_EQ(rsv.erase_if([](const RelocSentinel &r) { return r.value % 2 == 0; }), 4u);
        EXPECT_EQ(RelocSentinel::copies, 0);
        EXPECT_EQ(RelocSentinel::dtors, 4);
        ASSERT_EQ(rsv.size(), 4u);
        EXPECT_EQ(rsv[0].value, 1);
        EXPECT_EQ(rsv[3].value, 7);

        rsv.retain([](const RelocSentinel &r) { return r.value >= 5; });
        EXPECT_EQ(RelocSentinel::copies, 0);
        EXPECT_EQ(RelocSentinel::dtors, 6);
        ASSERT_EQ(rsv.size(), 2u);
        EXPECT_EQ(rsv[0].value, 5);
        EXPECT_EQ(rsv[1].value, 7);
    }
    EXPECT_EQ(RelocSentinel::dtors, 8);

    // Move-only Box<int> across heap storage.
    loia::SmallVec<loia::Box<int>, 2> sboxes;
    for (int i = 0; i < 5; ++i) sboxes.push_back(loia::make_box<int>(i));
    EXPECT_EQ(sboxes.erase_if([](const loia::Box<int> &b) { return *b % 2 == 0; }), 3u);
    ASSERT_EQ(sboxes.size(), 2u);
    EXPECT_EQ(*sboxes[0], 1);
    EXPECT_EQ(*sboxes[1], 3);
    sboxes.retain([](const loia::Box<int> &b) { return *b == 3; });
    ASSERT_EQ(sboxes.size(), 1u);
    EXPECT_EQ(*sboxes[0], 3);

    // Non-trivially-relocatable SelfRef (inline and heap).
    SelfRef::reset();
    {
        loia::SmallVec<SelfRef, 3> sr;
        for (int i = 0; i < 6; ++i) sr.emplace_back(i);
        ASSERT_TRUE(sr.is_heap());
        EXPECT_EQ(sr.erase_if([](const SelfRef &s) { return s.value < 2 || s.value == 4; }), 3u);
        ASSERT_EQ(sr.size(), 3u);
        EXPECT_EQ(sr[0].value, 2);
        EXPECT_EQ(sr[1].value, 3);
        EXPECT_EQ(sr[2].value, 5);
        for (const auto &item : sr) EXPECT_TRUE(item.valid());
    }
}

TEST(StringTest, SsoBoundariesAndNullTermination) {
    loia::String empty;
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.length(), 0u);
    EXPECT_EQ(empty.capacity(), 23u);
    EXPECT_EQ(empty.c_str()[0], '\0');

    const loia::usize lens[] = {0, 1, 2, 15, 22, 23, 24, 25, 31, 32, 33, 64, 1000};
    for (loia::usize len : lens) {
        std::string expected(len, 'a');
        for (loia::usize i = 0; i < len; ++i) {
            expected[i] = static_cast<char>('a' + (i % 26));
        }

        loia::String s(expected.data(), expected.size());
        EXPECT_EQ(s.size(), len);
        EXPECT_EQ(s.c_str()[len], '\0');
        EXPECT_EQ(s, expected);
        if (len <= 23) {
            EXPECT_EQ(s.capacity(), 23u);
        } else {
            EXPECT_GE(s.capacity(), 32u);
        }

        // Incremental push_back crossing SSO boundary at 23 -> 24.
        loia::String inc;
        for (char c : expected) {
            inc.push_back(c);
        }
        EXPECT_EQ(inc.size(), len);
        EXPECT_EQ(inc.c_str()[len], '\0');
        EXPECT_EQ(inc, s);

        // Copy & move preserve exact contents.
        loia::String cp = s;
        EXPECT_EQ(cp, s);
        loia::String mv = loia::move(cp);
        EXPECT_TRUE(cp.empty());
        EXPECT_EQ(cp.c_str()[0], '\0');
        EXPECT_EQ(mv, s);
        EXPECT_EQ(mv.c_str()[len], '\0');
    }

    // Shrink back from heap to SSO, plus String::repeated for 0, SSO, and heap counts.
    EXPECT_EQ(loia::String::repeated('x', 0), "");
    EXPECT_EQ(loia::String::repeated('x', 0).capacity(), 23u);
    loia::String s = loia::String::repeated('x', 100);
    EXPECT_GE(s.capacity(), 100u);
    s.resize(23);
    s.shrink_to_fit();
    EXPECT_EQ(s.size(), 23u);
    EXPECT_EQ(s.capacity(), 23u);
    EXPECT_EQ(s.c_str()[23], '\0');
    EXPECT_EQ(s, loia::String::repeated('x', 23));
}

TEST(StringTest, AliasingAppendAssignAndOperators) {
    // Self-append inside SSO.
    loia::String s = "abc";
    s.append(s);
    EXPECT_EQ(s, "abcabc");
    EXPECT_EQ(s.capacity(), 23u);

    // Self-append crossing SSO -> heap boundary.
    s = "0123456789012345"; // 16 chars
    s.append(s);            // 32 chars -> heap
    EXPECT_EQ(s, "01234567890123450123456789012345");
    EXPECT_EQ(s.size(), 32u);
    EXPECT_EQ(s.c_str()[32], '\0');

    // Self-append substring on heap forcing reallocation.
    s.append(s.view().substr(5, 20));
    EXPECT_EQ(s, "0123456789012345012345678901234556789012345012345678");

    // Self-assignment.
    auto &self_ref = s;
    s = self_ref;
    EXPECT_EQ(s.size(), 52u);

    // Overlapping assign from own substring.
    s.assign(s.view().substr(2, 6));
    EXPECT_EQ(s, "234567");

    // Concatenation operators.
    loia::String a = "hello";
    loia::StrView sep = ", ";
    loia::String b = "world";
    EXPECT_EQ(a + sep + b + '!', "hello, world!");
    EXPECT_EQ('[' + a + ']', "[hello]");
    EXPECT_EQ(sep + b, ", world");
    EXPECT_EQ("pre:" + a, "pre:hello");
    EXPECT_EQ(a + ":post", "hello:post");
    EXPECT_EQ(a + b, "helloworld");

    // Heterogeneous comparisons with StrView, const char*, std::string_view.
    EXPECT_EQ(a, "hello");
    EXPECT_EQ("hello", a);
    EXPECT_EQ(a, loia::StrView("hello"));
    EXPECT_EQ(loia::StrView("hello"), a);
    EXPECT_EQ(a, std::string_view("hello"));
    EXPECT_NE(a, "world");
    EXPECT_LT(a, "world");
    EXPECT_GT("world", a);
    EXPECT_LE(a, loia::StrView("hello"));
    EXPECT_GE(loia::StrView("hello"), a);
}

TEST(StringTest, SearchSubstrHashAndResize) {
    loia::String s = "engrave::loia::String";
    EXPECT_TRUE(s.starts_with("engrave"));
    EXPECT_TRUE(s.starts_with('e'));
    EXPECT_TRUE(s.ends_with("String"));
    EXPECT_TRUE(s.ends_with('g'));
    EXPECT_TRUE(s.contains("loia"));
    EXPECT_TRUE(s.contains(':'));
    static_assert(loia::SameAs<decltype(s.find("loia")), loia::Optional<loia::usize>>);
    static_assert(loia::SameAs<decltype(s.rfind(':')), loia::Optional<loia::usize>>);
    EXPECT_EQ(s.find("loia"), 9u);
    EXPECT_EQ(s.find("missing"), loia::nullopt);
    EXPECT_EQ(s.rfind(':'), 14u);
    EXPECT_EQ(s.rfind(':', 10), 8u);
    EXPECT_EQ(s.rfind("::", 7), 7u);
    EXPECT_EQ(s.rfind("::", 6), loia::nullopt);
    EXPECT_EQ(s.find_first_of(":S"), 7u);
    EXPECT_EQ(s.find_last_of(":S"), 15u);
    EXPECT_EQ(s.find_last_of(":S", 14), 14u);
    EXPECT_EQ(s.find_first_not_of("engrav"), 7u);
    EXPECT_EQ(s.find_last_not_of("gni"), 17u);
    EXPECT_EQ(s.substr(9, 4), "loia");
    EXPECT_EQ(s.substr(9), "loia::String");
    EXPECT_EQ(s.substr(9, 999), "loia::String");
    EXPECT_EQ(s.substr(s.size()), "");
    EXPECT_EQ(s.hash(), s.view().hash());
    EXPECT_EQ(loia::String("foobar").hash(), 0x85944171f73967e8ULL);

    // Implicit operator StrView and span() accessors.
    loia::StrView implicit_sv = s;
    EXPECT_EQ(implicit_sv, "engrave::loia::String");
    EXPECT_EQ(s.span().size(), s.size());
    const loia::String &cs = s;
    EXPECT_EQ(cs.span().size(), s.size());

    s.pop_back();
    EXPECT_EQ(s.back(), 'n');
    EXPECT_EQ(s.front(), 'e');

    s.resize_for_overwrite(4);
    s[0] = 't';
    s[1] = 'e';
    s[2] = 's';
    s[3] = 't';
    EXPECT_EQ(s, "test");
    EXPECT_EQ(s.c_str()[4], '\0');

    loia::String zero = loia::String::repeated('\0', 5);
    EXPECT_EQ(zero.size(), 5u);
    zero[2] = 'z';
    EXPECT_EQ(zero.find('z'), 2u);
    EXPECT_EQ(zero.get(2), 'z');
    EXPECT_EQ(zero.get(5), loia::nullopt);

    // append_repeated & assign_repeated across SSO and heap boundaries.
    loia::String rep = "hi";
    rep.append_repeated('!', 0);
    EXPECT_EQ(rep, "hi");
    rep.append_repeated('!', 3);
    EXPECT_EQ(rep, "hi!!!");
    rep.append_repeated('a', 30);
    EXPECT_EQ(rep.size(), 35u);
    EXPECT_TRUE(rep.starts_with("hi!!!"));
    EXPECT_TRUE(rep.ends_with("aaaaa"));
    rep.assign_repeated('z', 4);
    EXPECT_EQ(rep, "zzzz");
    rep.assign_repeated('q', 0);
    EXPECT_TRUE(rep.empty());
    rep.assign_repeated('m', 40);
    EXPECT_EQ(rep.size(), 40u);
    EXPECT_EQ(rep.get(0), 'm');
    EXPECT_EQ(rep.get(39), 'm');
    EXPECT_FALSE(rep.get(40).has_value());
}

TEST(StringTest, NulInclusiveSelfAliasing) {
    // 23-byte SSO: assign(data, size + 1) must grow to heap without corrupting tag byte.
    loia::String sso = "01234567890123456789012";
    ASSERT_EQ(sso.size(), 23u);
    ASSERT_EQ(sso.capacity(), 23u);
    sso.assign(sso.data(), sso.size() + 1);
    EXPECT_EQ(sso.size(), 24u);
    EXPECT_GE(sso.capacity(), 32u);
    EXPECT_EQ(sso.view().substr(0, 23), "01234567890123456789012");
    EXPECT_EQ(sso[23], '\0');
    EXPECT_EQ(sso.c_str()[24], '\0');

    // 23-byte SSO: append(data, size + 1) must preserve NUL and overlap safely.
    loia::String sso2 = "01234567890123456789012";
    ASSERT_EQ(sso2.size(), 23u);
    ASSERT_EQ(sso2.capacity(), 23u);
    sso2.append(sso2.data(), sso2.size() + 1);
    EXPECT_EQ(sso2.size(), 47u);
    EXPECT_EQ(sso2.view().substr(0, 23), "01234567890123456789012");
    EXPECT_EQ(sso2.view().substr(23, 23), "01234567890123456789012");
    EXPECT_EQ(sso2[46], '\0');
    EXPECT_EQ(sso2.c_str()[47], '\0');

    // Full heap string (size == capacity): assign and append including trailing NUL.
    loia::String heap = loia::String::repeated('a', 32);
    ASSERT_EQ(heap.size(), 32u);
    ASSERT_EQ(heap.capacity(), 32u);
    heap.assign(heap.data(), heap.size() + 1);
    EXPECT_EQ(heap.size(), 33u);
    EXPECT_EQ(heap.view().substr(0, 32), loia::String::repeated('a', 32));
    EXPECT_EQ(heap[32], '\0');
    EXPECT_EQ(heap.c_str()[33], '\0');

    loia::String heap2 = loia::String::repeated('b', 32);
    ASSERT_EQ(heap2.size(), 32u);
    ASSERT_EQ(heap2.capacity(), 32u);
    heap2.append(heap2.data(), heap2.size() + 1);
    EXPECT_EQ(heap2.size(), 65u);
    EXPECT_EQ(heap2.view().substr(0, 32), loia::String::repeated('b', 32));
    EXPECT_EQ(heap2.view().substr(32, 32), loia::String::repeated('b', 32));
    EXPECT_EQ(heap2[64], '\0');
    EXPECT_EQ(heap2.c_str()[65], '\0');

    // Pointer right at the NUL terminator byte (empty, SSO, heap).
    loia::String empty;
    empty.append(empty.c_str(), 1);
    EXPECT_EQ(empty.size(), 1u);
    EXPECT_EQ(empty[0], '\0');
    empty.assign(empty.c_str() + empty.size(), 1);
    EXPECT_EQ(empty.size(), 1u);
    EXPECT_EQ(empty[0], '\0');

    loia::String sso3 = "01234567890123456789012";
    sso3.assign(sso3.data() + 1, 23);
    EXPECT_EQ(sso3.size(), 23u);
    EXPECT_EQ(sso3.view().substr(0, 22), "1234567890123456789012");
    EXPECT_EQ(sso3[22], '\0');
    EXPECT_EQ(sso3.c_str()[23], '\0');
}

TEST(SmallVecTest, HeapToInlineToReEmplaceCycle) {
    // Trivial type cycle.
    loia::SmallVec<int, 4> sv;
    for (int i = 0; i < 10; ++i) sv.push_back(i);
    ASSERT_TRUE(sv.is_heap());
    sv.erase(sv.begin() + 3, sv.end());
    sv.shrink_to_fit();
    ASSERT_FALSE(sv.is_heap());
    EXPECT_EQ(sv.size(), 3u);
    sv.emplace_back(30);
    EXPECT_FALSE(sv.is_heap());
    EXPECT_EQ(sv[3], 30);
    sv.emplace_back(40);
    EXPECT_TRUE(sv.is_heap());
    EXPECT_EQ(sv.size(), 5u);
    EXPECT_EQ(sv[4], 40);

    // Non-trivial String + SelfRef cycle, including move-assign heap <- inline -> re-emplace.
    loia::SmallVec<loia::String, 2> svec;
    svec.emplace_back("long-heap-string-exceeding-23-bytes-0");
    svec.emplace_back("long-heap-string-exceeding-23-bytes-1");
    svec.emplace_back("long-heap-string-exceeding-23-bytes-2");
    ASSERT_TRUE(svec.is_heap());
    svec.pop_back();
    svec.pop_back();
    svec.shrink_to_fit();
    ASSERT_FALSE(svec.is_heap());
    svec.emplace_back("re-emplaced-inline");
    EXPECT_FALSE(svec.is_heap());
    EXPECT_EQ(svec[1], "re-emplaced-inline");
    svec.emplace_back("spilled-again");
    EXPECT_TRUE(svec.is_heap());

    loia::SmallVec<loia::String, 2> inline_src;
    inline_src.emplace_back("inline-only");
    svec = loia::move(inline_src);
    ASSERT_FALSE(svec.is_heap());
    EXPECT_EQ(svec.size(), 1u);
    svec.emplace_back("second-inline");
    EXPECT_EQ(svec[0], "inline-only");
    EXPECT_EQ(svec[1], "second-inline");

    SelfRef::reset();
    {
        loia::SmallVec<SelfRef, 2> sr;
        sr.emplace_back(1);
        sr.emplace_back(2);
        sr.emplace_back(3);
        ASSERT_TRUE(sr.is_heap());
        sr.pop_back();
        sr.pop_back();
        sr.shrink_to_fit();
        ASSERT_FALSE(sr.is_heap());
        EXPECT_TRUE(sr[0].valid());
        sr.emplace_back(22);
        EXPECT_FALSE(sr.is_heap());
        EXPECT_TRUE(sr[0].valid());
        EXPECT_TRUE(sr[1].valid());
        sr.emplace_back(33);
        EXPECT_TRUE(sr.is_heap());
        for (const auto &item : sr) EXPECT_TRUE(item.valid());
    }
}

struct SelfContainNode {
    static inline int live = 0;

    int id = 0;
    loia::SmallVec<loia::Box<SelfContainNode>, 2> kids;

    explicit SelfContainNode(int i) noexcept : id(i) { ++live; }

    SelfContainNode(SelfContainNode &&o) noexcept : id(o.id), kids(loia::move(o.kids)) { ++live; }

    SelfContainNode &operator=(SelfContainNode &&o) noexcept {
        if (this != &o) {
            id = o.id;
            kids = loia::move(o.kids);
        }
        return *this;
    }

    ~SelfContainNode() noexcept { --live; }
};

struct NonRelocNode;

struct NonRelocEdge {
    loia::Box<NonRelocNode> child;
    int tag = 0;
    int *self = nullptr;

    NonRelocEdge(loia::Box<NonRelocNode> c, int t) noexcept;
    NonRelocEdge(NonRelocEdge &&o) noexcept;
    NonRelocEdge &operator=(NonRelocEdge &&o) noexcept;
    ~NonRelocEdge() noexcept;

    [[nodiscard]] bool valid() const noexcept { return self == &tag; }
};

struct NonRelocNode {
    loia::SmallVec<NonRelocEdge, 2> edges;
};

NonRelocEdge::NonRelocEdge(loia::Box<NonRelocNode> c, int t) noexcept : child(loia::move(c)), tag(t), self(&tag) {}

NonRelocEdge::NonRelocEdge(NonRelocEdge &&o) noexcept : child(loia::move(o.child)), tag(o.tag), self(&tag) { o.tag = -1; }

NonRelocEdge &NonRelocEdge::operator=(NonRelocEdge &&o) noexcept {
    child = loia::move(o.child);
    tag = o.tag;
    self = &tag;
    o.tag = -1;
    return *this;
}

NonRelocEdge::~NonRelocEdge() noexcept { EXPECT_EQ(self, &tag); }

static_assert(!loia::TriviallyRelocatable<NonRelocEdge>);

TEST(SmallVecTest, SelfContainmentMoveAssignAllStorageCombinations) {
    auto make_tree = [](int root_id, int root_kids, int child0_kids) {
        SelfContainNode root(root_id);
        for (int i = 0; i < root_kids; ++i) {
            auto child = loia::make_box<SelfContainNode>(root_id * 10 + i + 1);
            if (i == 0) {
                for (int j = 0; j < child0_kids; ++j) {
                    child->kids.push_back(loia::make_box<SelfContainNode>(100 + j));
                }
            }
            root.kids.push_back(loia::move(child));
        }
        return root;
    };

    // 1. Heap root <- Heap child (enclosing SelfContainNode move-assign).
    SelfContainNode::live = 0;
    {
        SelfContainNode root = make_tree(1, 3, 3);
        ASSERT_TRUE(root.kids.is_heap());
        ASSERT_TRUE(root.kids[0]->kids.is_heap());
        ASSERT_EQ(SelfContainNode::live, 7);

        root = loia::move(*root.kids[0]);
        EXPECT_EQ(root.id, 11);
        EXPECT_TRUE(root.kids.is_heap());
        ASSERT_EQ(root.kids.size(), 3u);
        EXPECT_EQ(root.kids[0]->id, 100);
        EXPECT_EQ(root.kids[1]->id, 101);
        EXPECT_EQ(root.kids[2]->id, 102);
        EXPECT_EQ(SelfContainNode::live, 4);
    }
    EXPECT_EQ(SelfContainNode::live, 0);

    // 2. Heap root <- Inline child (other lives inside root's heap buffer via Box<SelfContainNode>).
    {
        SelfContainNode root = make_tree(2, 3, 2);
        ASSERT_TRUE(root.kids.is_heap());
        ASSERT_FALSE(root.kids[0]->kids.is_heap());
        ASSERT_EQ(SelfContainNode::live, 6);

        root = loia::move(*root.kids[0]);
        EXPECT_EQ(root.id, 21);
        EXPECT_FALSE(root.kids.is_heap());
        ASSERT_EQ(root.kids.size(), 2u);
        EXPECT_EQ(root.kids[0]->id, 100);
        EXPECT_EQ(root.kids[1]->id, 101);
        EXPECT_EQ(SelfContainNode::live, 3);
    }
    EXPECT_EQ(SelfContainNode::live, 0);

    // 3. Inline root <- Heap child.
    {
        SelfContainNode root = make_tree(3, 2, 3);
        ASSERT_FALSE(root.kids.is_heap());
        ASSERT_TRUE(root.kids[0]->kids.is_heap());
        ASSERT_EQ(SelfContainNode::live, 6);

        root = loia::move(*root.kids[0]);
        EXPECT_EQ(root.id, 31);
        EXPECT_TRUE(root.kids.is_heap());
        ASSERT_EQ(root.kids.size(), 3u);
        EXPECT_EQ(root.kids[0]->id, 100);
        EXPECT_EQ(root.kids[2]->id, 102);
        EXPECT_EQ(SelfContainNode::live, 4);
    }
    EXPECT_EQ(SelfContainNode::live, 0);

    // 4. Inline root <- Inline child (destroying root's inline Box frees child!).
    {
        SelfContainNode root = make_tree(4, 2, 2);
        ASSERT_FALSE(root.kids.is_heap());
        ASSERT_FALSE(root.kids[0]->kids.is_heap());
        ASSERT_EQ(SelfContainNode::live, 5);

        root = loia::move(*root.kids[0]);
        EXPECT_EQ(root.id, 41);
        EXPECT_FALSE(root.kids.is_heap());
        ASSERT_EQ(root.kids.size(), 2u);
        EXPECT_EQ(root.kids[0]->id, 100);
        EXPECT_EQ(root.kids[1]->id, 101);
        EXPECT_EQ(SelfContainNode::live, 3);
    }
    EXPECT_EQ(SelfContainNode::live, 0);

    // 5. Heap root <- Empty inline child, and Inline root <- Empty inline child.
    {
        SelfContainNode root_h = make_tree(5, 3, 0);
        ASSERT_TRUE(root_h.kids.is_heap());
        root_h = loia::move(*root_h.kids[0]);
        EXPECT_EQ(root_h.id, 51);
        EXPECT_FALSE(root_h.kids.is_heap());
        EXPECT_TRUE(root_h.kids.empty());
        EXPECT_EQ(SelfContainNode::live, 1);

        SelfContainNode root_i = make_tree(6, 1, 0);
        ASSERT_FALSE(root_i.kids.is_heap());
        root_i = loia::move(*root_i.kids[0]);
        EXPECT_EQ(root_i.id, 61);
        EXPECT_FALSE(root_i.kids.is_heap());
        EXPECT_TRUE(root_i.kids.empty());
        EXPECT_EQ(SelfContainNode::live, 2);
    }
    EXPECT_EQ(SelfContainNode::live, 0);

    // 6. Non-trivially-relocatable element type (uses move+dtor relocation path) for heap<-inline and inline<-inline.
    // Heap <- Inline with non-trivially-relocatable edges.
    {
        NonRelocNode root;
        for (int i = 0; i < 3; ++i) {
            auto c = loia::make_box<NonRelocNode>();
            if (i == 0) {
                c->edges.emplace_back(loia::make_box<NonRelocNode>(), 77);
            }
            root.edges.emplace_back(loia::move(c), i);
        }
        ASSERT_TRUE(root.edges.is_heap());
        ASSERT_FALSE(root.edges[0].child->edges.is_heap());
        root.edges = loia::move(root.edges[0].child->edges);
        EXPECT_FALSE(root.edges.is_heap());
        ASSERT_EQ(root.edges.size(), 1u);
        EXPECT_EQ(root.edges[0].tag, 77);
        EXPECT_TRUE(root.edges[0].valid());
    }

    // Inline <- Inline with non-trivially-relocatable edges.
    {
        NonRelocNode root;
        auto c = loia::make_box<NonRelocNode>();
        c->edges.emplace_back(loia::make_box<NonRelocNode>(), 88);
        c->edges.emplace_back(loia::make_box<NonRelocNode>(), 99);
        root.edges.emplace_back(loia::move(c), 1);
        ASSERT_FALSE(root.edges.is_heap());
        ASSERT_FALSE(root.edges[0].child->edges.is_heap());
        root.edges = loia::move(root.edges[0].child->edges);
        EXPECT_FALSE(root.edges.is_heap());
        ASSERT_EQ(root.edges.size(), 2u);
        EXPECT_EQ(root.edges[0].tag, 88);
        EXPECT_EQ(root.edges[1].tag, 99);
        EXPECT_TRUE(root.edges[0].valid());
        EXPECT_TRUE(root.edges[1].valid());
    }
}

TEST(ContainersSwapTest, QualifiedAndAdlSwapUseSpecializedOverloads) {
    // Vec: qualified loia::swap exchanges backing pointers with 0 element moves.
    loia::Vec<int> v1 = loia::Vec<int>::of(1, 2, 3);
    loia::Vec<int> v2 = loia::Vec<int>::of(4, 5);
    const int *p1 = v1.data();
    const int *p2 = v2.data();
    loia::swap(v1, v2);
    EXPECT_EQ(v1.data(), p2);
    EXPECT_EQ(v2.data(), p1);

    // String: qualified loia::swap exchanges heap pointers directly.
    loia::String s1("long-heap-string-alpha-exceeding-23-bytes");
    loia::String s2("long-heap-string-beta-exceeding-23-bytes");
    const char *sp1 = s1.data();
    const char *sp2 = s2.data();
    loia::swap(s1, s2);
    EXPECT_EQ(s1.data(), sp2);
    EXPECT_EQ(s2.data(), sp1);

    // SmallVec: qualified loia::swap on heap buffers exchanges pointers with 0 element moves.
    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 2> sv1;
        loia::SmallVec<RelocSentinel, 2> sv2;
        for (int i = 0; i < 4; ++i) sv1.emplace_back(i);
        for (int i = 10; i < 15; ++i) sv2.emplace_back(i);
        ASSERT_TRUE(sv1.is_heap());
        ASSERT_TRUE(sv2.is_heap());
        const RelocSentinel *svp1 = sv1.data();
        const RelocSentinel *svp2 = sv2.data();
        loia::swap(sv1, sv2);
        EXPECT_EQ(sv1.data(), svp2);
        EXPECT_EQ(sv2.data(), svp1);
        EXPECT_EQ(RelocSentinel::moves, 0);
    }
}

#if defined(__cpp_exceptions)

struct ThrowErr {};

struct ThrowCopyNothrowMove {
    static inline int live = 0;
    static inline int copy_countdown = -1;
    static inline int default_countdown = -1;

    static void reset(int copy_cd = -1, int default_cd = -1) {
        live = 0;
        copy_countdown = copy_cd;
        default_countdown = default_cd;
    }

    int value = 0;

    ThrowCopyNothrowMove() : value(0) {
        if (default_countdown == 0) throw ThrowErr{};
        if (default_countdown > 0) --default_countdown;
        ++live;
    }

    explicit ThrowCopyNothrowMove(int v) noexcept : value(v) { ++live; }

    ThrowCopyNothrowMove(const ThrowCopyNothrowMove &o) : value(o.value) {
        if (copy_countdown == 0) throw ThrowErr{};
        if (copy_countdown > 0) --copy_countdown;
        ++live;
    }

    ThrowCopyNothrowMove &operator=(const ThrowCopyNothrowMove &o) {
        if (copy_countdown == 0) throw ThrowErr{};
        if (copy_countdown > 0) --copy_countdown;
        value = o.value;
        return *this;
    }

    ThrowCopyNothrowMove(ThrowCopyNothrowMove &&o) noexcept : value(o.value) {
        o.value = -1;
        ++live;
    }

    ThrowCopyNothrowMove &operator=(ThrowCopyNothrowMove &&o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }

    ~ThrowCopyNothrowMove() noexcept { --live; }
};

struct ThrowMove {
    static inline int live = 0;
    static inline int move_countdown = -1;
    static inline int copy_countdown = -1;

    static void reset(int move_cd = -1, int copy_cd = -1) {
        live = 0;
        move_countdown = move_cd;
        copy_countdown = copy_cd;
    }

    int value = 0;
    int *self = nullptr;

    explicit ThrowMove(int v = 0) noexcept : value(v), self(&value) { ++live; }

    ThrowMove(const ThrowMove &o) : value(o.value), self(&value) {
        if (copy_countdown == 0) throw ThrowErr{};
        if (copy_countdown > 0) --copy_countdown;
        ++live;
    }

    ThrowMove &operator=(const ThrowMove &o) {
        if (copy_countdown == 0) throw ThrowErr{};
        if (copy_countdown > 0) --copy_countdown;
        value = o.value;
        self = &value;
        return *this;
    }

    ThrowMove(ThrowMove &&o) : value(o.value), self(&value) {
        if (move_countdown == 0) throw ThrowErr{};
        if (move_countdown > 0) --move_countdown;
        o.value = -1;
        ++live;
    }

    ThrowMove &operator=(ThrowMove &&o) {
        if (move_countdown == 0) throw ThrowErr{};
        if (move_countdown > 0) --move_countdown;
        value = o.value;
        self = &value;
        o.value = -1;
        return *this;
    }

    ~ThrowMove() noexcept {
        EXPECT_EQ(self, &value);
        --live;
    }

    [[nodiscard]] bool valid() const noexcept { return self == &value; }
};

static_assert(noexcept(loia::declval<loia::Vec<int> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::Vec<SelfRef> &>().try_reserve(10)));
static_assert(!noexcept(loia::declval<loia::Vec<ThrowMove> &>().try_reserve(10)));
static_assert(!noexcept(loia::declval<loia::Vec<ThrowMove> &>().try_reserve_exact(10)));
static_assert(noexcept(loia::declval<loia::SmallVec<int, 4> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::SmallVec<SelfRef, 4> &>().try_reserve(10)));
static_assert(!noexcept(loia::declval<loia::SmallVec<ThrowMove, 4> &>().try_reserve(10)));
static_assert(!noexcept(loia::declval<loia::SmallVec<ThrowMove, 4> &>().try_reserve_exact(10)));

TEST(VecExceptionSafetyTest, ConstructorsGrowthAndMiddleInsert) {
    // 1. Default ctor (usize) throwing mid-way.
    ThrowCopyNothrowMove::reset(-1, 3);
    EXPECT_THROW((loia::Vec<ThrowCopyNothrowMove>(8)), ThrowErr);
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 2. filled(count, val) throwing mid-way.
    ThrowCopyNothrowMove::reset(2, -1);
    {
        ThrowCopyNothrowMove proto(42);
        EXPECT_THROW((loia::ignore = loia::Vec<ThrowCopyNothrowMove>::filled(6, proto)), ThrowErr);
    }
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 3. Copy ctor throwing mid-way.
    ThrowCopyNothrowMove::reset();
    {
        loia::Vec<ThrowCopyNothrowMove> src;
        for (int i = 0; i < 6; ++i) src.emplace_back(i);
        ThrowCopyNothrowMove::copy_countdown = 3;
        EXPECT_THROW((loia::Vec<ThrowCopyNothrowMove>(src)), ThrowErr);
        EXPECT_EQ(ThrowCopyNothrowMove::live, 6);
    }
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 4. Middle insert with throwing copy ctor (both in-place and realloc) leaves vector intact (no dead hole!).
    ThrowCopyNothrowMove::reset();
    {
        loia::Vec<ThrowCopyNothrowMove> v;
        v.reserve_exact(8);
        for (int i = 0; i < 4; ++i) v.emplace_back(i * 10);
        ThrowCopyNothrowMove val(99);
        ThrowCopyNothrowMove::copy_countdown = 0;
        EXPECT_THROW(v.insert(v.begin() + 1, val), ThrowErr);
        EXPECT_EQ(v.size(), 4u);
        for (int i = 0; i < 4; ++i) EXPECT_EQ(v[static_cast<loia::usize>(i)].value, i * 10);
        EXPECT_EQ(ThrowCopyNothrowMove::live, 5);

        v.shrink_to_fit();
        ThrowCopyNothrowMove::copy_countdown = 0;
        EXPECT_THROW(v.insert(v.begin() + 2, val), ThrowErr);
        EXPECT_EQ(v.size(), 4u);
        for (int i = 0; i < 4; ++i) EXPECT_EQ(v[static_cast<loia::usize>(i)].value, i * 10);
    }
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 5. Throwing move ctor during growth & middle insert (both in-place and realloc).
    ThrowMove::reset();
    {
        loia::Vec<ThrowMove> v;
        v.reserve_exact(4);
        for (int i = 0; i < 4; ++i) v.emplace_back(i + 1);
        ThrowMove::move_countdown = 2;
        EXPECT_THROW(loia::ignore = v.try_reserve(16), ThrowErr);
        EXPECT_EQ(v.size(), 4u);
        for (const auto &item : v) EXPECT_TRUE(item.valid());
        EXPECT_EQ(ThrowMove::live, 4);

        // Throwing move during middle insert (realloc).
        ThrowMove extra(99);
        ThrowMove::move_countdown = 1;
        EXPECT_THROW(v.insert(v.begin() + 2, extra), ThrowErr);
        EXPECT_EQ(v.size(), 4u);
        for (const auto &item : v) EXPECT_TRUE(item.valid());

        // Throwing move during middle insert (with spare capacity).
        ThrowMove::move_countdown = -1;
        v.reserve_exact(8);
        ThrowMove::move_countdown = 2;
        EXPECT_THROW(v.insert(v.begin() + 1, extra), ThrowErr);
        EXPECT_EQ(v.size(), 4u);
        for (const auto &item : v) EXPECT_TRUE(item.valid());
    }
    EXPECT_EQ(ThrowMove::live, 0);
}

TEST(SmallVecExceptionSafetyTest, ConstructorsGrowthShrinkAndMiddleInsert) {
    // 1. Default ctor throwing (both inline and heap).
    ThrowCopyNothrowMove::reset(-1, 2);
    EXPECT_THROW((loia::SmallVec<ThrowCopyNothrowMove, 4>(3)), ThrowErr);
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    ThrowCopyNothrowMove::reset(-1, 4);
    EXPECT_THROW((loia::SmallVec<ThrowCopyNothrowMove, 4>(8)), ThrowErr);
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 2. filled(count, val) throwing (heap).
    ThrowCopyNothrowMove::reset(3, -1);
    {
        ThrowCopyNothrowMove proto(7);
        EXPECT_THROW((loia::ignore = loia::SmallVec<ThrowCopyNothrowMove, 2>::filled(6, proto)), ThrowErr);
    }
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 3. Copy ctor throwing (heap).
    ThrowCopyNothrowMove::reset();
    {
        loia::SmallVec<ThrowCopyNothrowMove, 2> src;
        for (int i = 0; i < 5; ++i) src.emplace_back(i);
        ThrowCopyNothrowMove::copy_countdown = 3;
        EXPECT_THROW((loia::SmallVec<ThrowCopyNothrowMove, 2>(src)), ThrowErr);
        EXPECT_EQ(ThrowCopyNothrowMove::live, 5);
    }
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 4. Middle insert with throwing copy ctor (inline in-place and spill).
    ThrowCopyNothrowMove::reset();
    {
        loia::SmallVec<ThrowCopyNothrowMove, 4> sv;
        sv.emplace_back(1);
        sv.emplace_back(2);
        sv.emplace_back(3);
        ThrowCopyNothrowMove val(99);
        ThrowCopyNothrowMove::copy_countdown = 0;
        EXPECT_THROW(sv.insert(sv.begin() + 1, val), ThrowErr);
        EXPECT_EQ(sv.size(), 3u);
        EXPECT_EQ(sv[0].value, 1);
        EXPECT_EQ(sv[1].value, 2);
        EXPECT_EQ(sv[2].value, 3);

        sv.emplace_back(4);
        ThrowCopyNothrowMove::copy_countdown = 0;
        EXPECT_THROW(sv.insert(sv.begin() + 2, val), ThrowErr);
        EXPECT_EQ(sv.size(), 4u);
        EXPECT_FALSE(sv.is_heap());
    }
    EXPECT_EQ(ThrowCopyNothrowMove::live, 0);

    // 5. Throwing move ctor during inline->heap growth, heap->heap growth, middle insert, and shrink_to_fit.
    ThrowMove::reset();
    {
        loia::SmallVec<ThrowMove, 3> sv;
        sv.emplace_back(10);
        sv.emplace_back(20);
        sv.emplace_back(30);
        ASSERT_FALSE(sv.is_heap());

        // Inline -> heap throw.
        ThrowMove::move_countdown = 1;
        EXPECT_THROW(loia::ignore = sv.try_reserve(10), ThrowErr);
        EXPECT_FALSE(sv.is_heap());
        EXPECT_EQ(sv.size(), 3u);
        for (const auto &item : sv) EXPECT_TRUE(item.valid());
        EXPECT_EQ(ThrowMove::live, 3);

        // Succeed inline -> heap, then throw on heap -> heap grow.
        ThrowMove::move_countdown = -1;
        ASSERT_TRUE(sv.try_reserve_exact(4));
        ASSERT_TRUE(sv.is_heap());
        sv.emplace_back(40);
        ThrowMove::move_countdown = 2;
        EXPECT_THROW(sv.push_back(ThrowMove(50)), ThrowErr);
        EXPECT_EQ(sv.size(), 4u);
        for (const auto &item : sv) EXPECT_TRUE(item.valid());

        // Throw on middle insert.
        ThrowMove extra(99);
        ThrowMove::move_countdown = 2;
        EXPECT_THROW(sv.insert(sv.begin() + 1, extra), ThrowErr);
        EXPECT_EQ(sv.size(), 4u);
        for (const auto &item : sv) EXPECT_TRUE(item.valid());

        // Throw on heap -> inline shrink_to_fit.
        ThrowMove::move_countdown = -1;
        sv.pop_back();
        ASSERT_EQ(sv.size(), 3u);
        ThrowMove::move_countdown = 1;
        EXPECT_THROW(sv.shrink_to_fit(), ThrowErr);
        EXPECT_TRUE(sv.is_heap());
        EXPECT_EQ(sv.size(), 3u);
        for (const auto &item : sv) EXPECT_TRUE(item.valid());

        // Throw on heap <- inline move-assign restores heap storage without leak or UAF.
        ThrowMove::move_countdown = -1;
        loia::SmallVec<ThrowMove, 3> inline_src;
        inline_src.emplace_back(100);
        inline_src.emplace_back(200);
        ASSERT_FALSE(inline_src.is_heap());
        ThrowMove::move_countdown = 1;
        EXPECT_THROW(sv = loia::move(inline_src), ThrowErr);
        EXPECT_TRUE(sv.is_heap());
        EXPECT_EQ(sv.size(), 3u);
        for (const auto &item : sv) EXPECT_TRUE(item.valid());

        // Throw on heap <-> inline swap restores heap pointer and leaves both vectors valid.
        ThrowMove::move_countdown = -1;
        loia::SmallVec<ThrowMove, 3> inline_b;
        inline_b.emplace_back(300);
        inline_b.emplace_back(400);
        ASSERT_TRUE(sv.is_heap());
        ASSERT_FALSE(inline_b.is_heap());
        ThrowMove::move_countdown = 1;
        EXPECT_THROW(loia::swap(sv, inline_b), ThrowErr);
        EXPECT_TRUE(sv.is_heap());
        EXPECT_EQ(sv.size(), 3u);
        for (const auto &item : sv) EXPECT_TRUE(item.valid());
        EXPECT_FALSE(inline_b.is_heap());
        EXPECT_EQ(inline_b.size(), 2u);
        for (const auto &item : inline_b) EXPECT_TRUE(item.valid());
    }
    EXPECT_EQ(ThrowMove::live, 0);

    // 6. Throwing predicate mid-erase_if on Vec & SmallVec (trivially copyable, Box<int>, move-assignable, placement-move).
    {
        loia::Vec<int> iv = loia::Vec<int>::of(0, 1, 2, 3, 4, 5);
        EXPECT_THROW(loia::ignore = iv.erase_if([](int x) {
            if (x == 4) throw ThrowErr{};
            return x == 1 || x == 3;
        }),
                     ThrowErr);
        EXPECT_EQ(iv, loia::Vec<int>::of(0, 2, 4, 5));

        loia::Vec<loia::Box<int>> bv;
        for (int i = 0; i < 6; ++i) bv.push_back(loia::make_box<int>(i));
        EXPECT_THROW(loia::ignore = bv.erase_if([](const loia::Box<int> &b) {
            if (*b == 4) throw ThrowErr{};
            return *b == 1 || *b == 3;
        }),
                     ThrowErr);
        ASSERT_EQ(bv.size(), 4u);
        EXPECT_EQ(*bv[0], 0);
        EXPECT_EQ(*bv[1], 2);
        EXPECT_EQ(*bv[2], 4);
        EXPECT_EQ(*bv[3], 5);

        int const_elem_live = 0;

        struct ConstElem {
            int *live;
            const int x;

            ConstElem(int *counter, int v) noexcept : live(counter), x(v) { ++(*live); }

            ConstElem(ConstElem &&o) noexcept : live(o.live), x(o.x) { ++(*live); }

            ConstElem &operator=(ConstElem &&) = delete;

            ~ConstElem() noexcept { --(*live); }
        };

        {
            loia::Vec<ConstElem> cv;
            for (int i = 0; i < 6; ++i) cv.emplace_back(&const_elem_live, i);
            EXPECT_THROW(loia::ignore = cv.erase_if([](const ConstElem &e) {
                if (e.x == 4) throw ThrowErr{};
                return e.x == 1 || e.x == 3;
            }),
                         ThrowErr);
            ASSERT_EQ(cv.size(), 4u);
            EXPECT_EQ(cv[0].x, 0);
            EXPECT_EQ(cv[1].x, 2);
            EXPECT_EQ(cv[2].x, 4);
            EXPECT_EQ(cv[3].x, 5);
        }
        EXPECT_EQ(const_elem_live, 0);
    }

    RelocSentinel::reset();
    {
        loia::Vec<RelocSentinel> v;
        for (int i = 0; i < 6; ++i) v.emplace_back(i);
        EXPECT_THROW(loia::ignore = v.erase_if([](const RelocSentinel &r) {
            if (r.value == 4) throw ThrowErr{};
            return r.value == 1 || r.value == 3;
        }),
                     ThrowErr);
        ASSERT_EQ(v.size(), 4u);
        EXPECT_EQ(v[0].value, 0);
        EXPECT_EQ(v[1].value, 2);
        EXPECT_EQ(v[2].value, 4);
        EXPECT_EQ(v[3].value, 5);
    }
    EXPECT_EQ(RelocSentinel::dtors, 6);

    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 4> sv;
        for (int i = 0; i < 6; ++i) sv.emplace_back(i);
        EXPECT_THROW(loia::ignore = sv.erase_if([](const RelocSentinel &r) {
            if (r.value == 4) throw ThrowErr{};
            return r.value == 1 || r.value == 3;
        }),
                     ThrowErr);
        ASSERT_EQ(sv.size(), 4u);
        EXPECT_EQ(sv[0].value, 0);
        EXPECT_EQ(sv[1].value, 2);
        EXPECT_EQ(sv[2].value, 4);
        EXPECT_EQ(sv[3].value, 5);
    }
    EXPECT_EQ(RelocSentinel::dtors, 6);
}

#endif // defined(__cpp_exceptions)

} // namespace
