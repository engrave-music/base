#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <loia/arc.h>
#include <loia/box.h>
#include <loia/btree.h>
#include <loia/flat_set.h>
#include <loia/rng.h>
#include <loia/str_view.h>
#include <loia/string.h>

namespace loia::detail {

struct BTreeDebugAccess {
    template <class Container>
    static usize verify_invariants(const Container &c) {
        using Impl = typename Container::Impl;
        using Node = typename Impl::Node;
        const Impl &t = c.tree_;
        if (t.size_ == 0) {
            EXPECT_EQ(t.root_, nullptr);
            EXPECT_EQ(t.leftmost_, nullptr);
            EXPECT_EQ(t.rightmost_, nullptr);
            EXPECT_EQ(c.begin(), c.end());
            EXPECT_EQ(c.rbegin(), c.rend());
            return 0;
        }
        EXPECT_NE(t.root_, nullptr);
        EXPECT_NE(t.leftmost_, nullptr);
        EXPECT_NE(t.rightmost_, nullptr);
        if (!t.root_) return 0;

        EXPECT_EQ(t.root_->parent, nullptr);
        EXPECT_EQ(t.root_->pos_in_parent, 0u);

        usize counted = 0;
        usize leaf_depth = 0;
        bool has_leaf_depth = false;
        const typename Impl::key_type *prev_key = nullptr;

        auto dfs = [&](auto &self, const Node *n, usize depth) -> void {
            if (n == t.root_) {
                EXPECT_GE(n->count, 1u);
                EXPECT_LE(n->count, Impl::kMaxSlots);
            } else {
                EXPECT_GE(n->count, Impl::kMinSlots);
                EXPECT_LE(n->count, Impl::kMaxSlots);
            }
            if (n->is_leaf) {
                if (!has_leaf_depth) {
                    leaf_depth = depth;
                    has_leaf_depth = true;
                } else {
                    EXPECT_EQ(depth, leaf_depth);
                }
                for (u16 i = 0; i < n->count; ++i) {
                    const auto &slot = Impl::slot_ref_const(n, i);
                    const auto &k = [&]() -> const auto & {
                        if constexpr (Impl::is_map) {
                            return slot.first;
                        } else {
                            return slot;
                        }
                    }();
                    if (prev_key != nullptr) {
                        if constexpr (Impl::is_multi) {
                            EXPECT_FALSE(static_cast<bool>(t.comp_(k, *prev_key)));
                        } else {
                            EXPECT_TRUE(static_cast<bool>(t.comp_(*prev_key, k)));
                        }
                    }
                    prev_key = loia::addressof(k);
                    ++counted;
                }
                return;
            }
            for (u16 i = 0; i <= n->count; ++i) {
                const Node *ch = Impl::child_const(n, i);
                EXPECT_NE(ch, nullptr);
                if (!ch) continue;
                EXPECT_EQ(ch->parent, n);
                EXPECT_EQ(ch->pos_in_parent, i);
                self(self, ch, depth + 1);
                if (i < n->count) {
                    const auto &slot = Impl::slot_ref_const(n, i);
                    const auto &k = [&]() -> const auto & {
                        if constexpr (Impl::is_map) {
                            return slot.first;
                        } else {
                            return slot;
                        }
                    }();
                    if (prev_key != nullptr) {
                        if constexpr (Impl::is_multi) {
                            EXPECT_FALSE(static_cast<bool>(t.comp_(k, *prev_key)));
                        } else {
                            EXPECT_TRUE(static_cast<bool>(t.comp_(*prev_key, k)));
                        }
                    }
                    prev_key = loia::addressof(k);
                    ++counted;
                }
            }
        };
        dfs(dfs, t.root_, 1);
        EXPECT_EQ(counted, t.size_);

        const Node *lm = t.root_;
        while (!lm->is_leaf) lm = Impl::child_const(lm, 0);
        EXPECT_EQ(t.leftmost_, lm);

        const Node *rm = t.root_;
        while (!rm->is_leaf) rm = Impl::child_const(rm, rm->count);
        EXPECT_EQ(t.rightmost_, rm);

        return leaf_depth;
    }
};

} // namespace loia::detail

namespace {

template <class T>
concept HasHasherTypedef = requires { typename T::hasher; };

template <class C>
concept HasIsTransparent = requires { typename C::is_transparent; };

struct NonTrivRelocComp {
    int bias = 0;
    int *self = nullptr;

    explicit NonTrivRelocComp(int b = 0) noexcept : bias(b), self(&bias) {}

    NonTrivRelocComp(const NonTrivRelocComp &o) noexcept : bias(o.bias), self(&bias) {}

    NonTrivRelocComp &operator=(const NonTrivRelocComp &o) noexcept {
        bias = o.bias;
        self = &bias;
        return *this;
    }

    ~NonTrivRelocComp() noexcept {}

    bool operator()(int a, int b) const noexcept { return (a + bias) < (b + bias); }
};

struct SelfRefVal {
    static inline int live_count = 0;
    int value = 0;
    int *self = nullptr;

    explicit SelfRefVal(int v = 0) noexcept : value(v), self(&value) { ++live_count; }

    SelfRefVal(const SelfRefVal &o) noexcept : value(o.value), self(&value) { ++live_count; }

    SelfRefVal &operator=(const SelfRefVal &o) noexcept {
        value = o.value;
        self = &value;
        return *this;
    }

    SelfRefVal(SelfRefVal &&o) noexcept : value(o.value), self(&value) {
        o.value = -1;
        ++live_count;
    }

    SelfRefVal &operator=(SelfRefVal &&o) noexcept {
        value = o.value;
        self = &value;
        o.value = -1;
        return *this;
    }

    ~SelfRefVal() noexcept {
        EXPECT_EQ(self, &value);
        --live_count;
    }

    bool valid() const noexcept { return self == &value; }

    friend bool operator==(const SelfRefVal &a, const SelfRefVal &b) noexcept { return a.value == b.value; }

    friend bool operator<(const SelfRefVal &a, const SelfRefVal &b) noexcept { return a.value < b.value; }
};

struct TrackedKey {
    static inline int constructions = 0;
    static inline int str_constructions = 0;
    static inline int live = 0;

    loia::String text{};

    TrackedKey() {
        ++constructions;
        ++live;
    }

    explicit TrackedKey(loia::StrView sv) : text(sv) {
        ++constructions;
        ++str_constructions;
        ++live;
    }

    TrackedKey(const char *s) : text(s) {
        ++constructions;
        ++str_constructions;
        ++live;
    }

    TrackedKey(const TrackedKey &o) : text(o.text) {
        ++constructions;
        ++live;
    }

    TrackedKey(TrackedKey &&o) noexcept : text(loia::move(o.text)) {
        ++constructions;
        ++live;
    }

    TrackedKey &operator=(const TrackedKey &o) {
        text = o.text;
        return *this;
    }

    TrackedKey &operator=(TrackedKey &&o) noexcept {
        text = loia::move(o.text);
        return *this;
    }

    ~TrackedKey() noexcept { --live; }

    friend bool operator==(const TrackedKey &a, const TrackedKey &b) noexcept { return a.text == b.text; }

    friend bool operator<(const TrackedKey &a, const TrackedKey &b) noexcept { return a.text < b.text; }

    friend bool operator<(const TrackedKey &a, loia::StrView b) noexcept { return a.text < b; }

    friend bool operator<(loia::StrView a, const TrackedKey &b) noexcept { return a < b.text; }
};

struct TrackedCharString {
    static inline int constructions = 0;
    static inline int live = 0;

    loia::String text{};

    TrackedCharString() {
        ++constructions;
        ++live;
    }

    explicit TrackedCharString(loia::StrView sv) : text(sv) {
        ++constructions;
        ++live;
    }

    TrackedCharString(const char *s) : text(s) {
        ++constructions;
        ++live;
    }

    TrackedCharString(const TrackedCharString &o) : text(o.text) {
        ++constructions;
        ++live;
    }

    TrackedCharString(TrackedCharString &&o) noexcept : text(loia::move(o.text)) {
        ++constructions;
        ++live;
    }

    TrackedCharString &operator=(const TrackedCharString &o) = default;
    TrackedCharString &operator=(TrackedCharString &&o) noexcept = default;

    ~TrackedCharString() noexcept { --live; }

    const char *data() const noexcept { return text.data(); }

    loia::usize size() const noexcept { return text.size(); }
};

struct ConstMemberEntry {
    const int id;
    int v;

    ConstMemberEntry(int i, int val) noexcept : id(i), v(val) {}

    ConstMemberEntry(const ConstMemberEntry &) noexcept = default;
    ConstMemberEntry(ConstMemberEntry &&) noexcept = default;
    ConstMemberEntry &operator=(const ConstMemberEntry &) = delete;
    ConstMemberEntry &operator=(ConstMemberEntry &&) = delete;
};

struct ForeignPair {
    int first;
    int second;
};

struct ForeignBoxPair {
    int first;
    loia::Box<int> second;
};

struct ArcBTreeNode {
    static inline int live = 0;
    int id = 0;
    loia::BTreeMap<int, loia::Arc<ArcBTreeNode>> children{};

    explicit ArcBTreeNode(int i) noexcept : id(i) { ++live; }

    ~ArcBTreeNode() noexcept { --live; }
};

struct ArcFlatNode {
    static inline int live = 0;
    int id = 0;
    loia::FlatMap<int, loia::Arc<ArcFlatNode>> children{};

    explicit ArcFlatNode(int i) noexcept : id(i) { ++live; }

    ~ArcFlatNode() noexcept { --live; }
};

struct DerivedBTreeMap : public loia::BTreeMap<int, int> {
    using loia::BTreeMap<int, int>::BTreeMap;
};

class PrivateBTreeMultiMap : private loia::BTreeMultiMap<int, int> {
    using Base = loia::BTreeMultiMap<int, int>;

public:
    using Base::cbegin;
    using Base::cend;
    using Base::crbegin;
    using Base::crend;
    using Base::emplace;
    using Base::empty;
    using Base::size;
};

bool rev_int_cmp(int a, int b) noexcept { return a > b; }

// Static trait, iterator concept, and API contract checks.
static_assert(loia::TriviallyRelocatable<loia::BTreeMap<int, int>>);
static_assert(loia::TriviallyRelocatable<loia::BTreeSet<int>>);
static_assert(loia::TriviallyRelocatable<loia::BTreeMultiMap<int, int>>);
static_assert(loia::TriviallyRelocatable<loia::BTreeMultiSet<int>>);
static_assert(loia::TriviallyRelocatable<loia::FlatSet<int>>);
static_assert(loia::TriviallyRelocatable<loia::FlatMap<int, int>>);
static_assert(loia::TriviallyRelocatable<loia::BTreeSet<int, bool (*)(int, int)>>);
static_assert(!loia::TriviallyRelocatable<loia::BTreeSet<int, NonTrivRelocComp>>);
static_assert(!loia::TriviallyRelocatable<loia::FlatSet<int, NonTrivRelocComp>>);

static_assert(!HasHasherTypedef<loia::BTreeMap<int, int>>);
static_assert(!HasHasherTypedef<loia::BTreeSet<int>>);
static_assert(!HasHasherTypedef<loia::BTreeMultiMap<int, int>>);
static_assert(!HasHasherTypedef<loia::BTreeMultiSet<int>>);
static_assert(!HasHasherTypedef<loia::FlatSet<int>>);
static_assert(!HasHasherTypedef<loia::FlatMap<int, int>>);

static_assert(!loia::Copyable<loia::BTreeMap<int, loia::Box<int>>>);
static_assert(!loia::Copyable<loia::FlatMap<int, loia::Box<int>>>);

static_assert(!HasIsTransparent<loia::BTreeMap<int, int>::key_compare>);
static_assert(!HasIsTransparent<loia::BTreeSet<float>::key_compare>);
static_assert(!HasIsTransparent<loia::FlatSet<int *>::key_compare>);
static_assert(!HasIsTransparent<loia::FlatMap<TrackedKey, int>::key_compare>);
static_assert(HasIsTransparent<loia::BTreeMap<loia::String, int>::key_compare>);
static_assert(HasIsTransparent<loia::BTreeSet<loia::StrView>::key_compare>);
static_assert(HasIsTransparent<loia::FlatMap<TrackedCharString, int>::key_compare>);
static_assert(HasIsTransparent<loia::FlatSet<loia::String>::key_compare>);

static_assert(std::bidirectional_iterator<loia::BTreeMap<int, int>::iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeMap<int, int>::const_iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeMap<int, int>::reverse_iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeMap<int, int>::const_reverse_iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeSet<int>::iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeSet<int>::reverse_iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeMultiMap<int, int>::iterator>);
static_assert(std::bidirectional_iterator<loia::BTreeMultiSet<int>::iterator>);

static_assert(std::random_access_iterator<loia::FlatSet<int>::iterator>);
static_assert(std::random_access_iterator<loia::FlatSet<int>::const_iterator>);
static_assert(std::random_access_iterator<loia::FlatSet<int>::reverse_iterator>);
static_assert(std::random_access_iterator<loia::FlatSet<int>::const_reverse_iterator>);
static_assert(std::random_access_iterator<loia::FlatMap<int, int>::iterator>);
static_assert(std::random_access_iterator<loia::FlatMap<int, int>::const_iterator>);
static_assert(std::random_access_iterator<loia::FlatMap<int, int>::reverse_iterator>);
static_assert(std::random_access_iterator<loia::FlatMap<int, int>::const_reverse_iterator>);

static_assert(loia::is_convertible_v<loia::BTreeMap<int, int>::iterator, loia::BTreeMap<int, int>::const_iterator>);
static_assert(loia::is_convertible_v<loia::BTreeMap<int, int>::reverse_iterator, loia::BTreeMap<int, int>::const_reverse_iterator>);
static_assert(loia::is_convertible_v<loia::FlatMap<int, int>::iterator, loia::FlatMap<int, int>::const_iterator>);
static_assert(loia::is_convertible_v<loia::FlatMap<int, int>::reverse_iterator, loia::FlatMap<int, int>::const_reverse_iterator>);

TEST(BTreeMapTest, EmptyAndBasicOperations) {
    loia::BTreeMap<int, int> m;
    EXPECT_TRUE(m.empty());
    EXPECT_EQ(m.size(), 0u);
    EXPECT_EQ(m.begin(), m.end());
    EXPECT_EQ(m.cbegin(), m.cend());
    EXPECT_EQ(m.rbegin(), m.rend());
    EXPECT_EQ(m.crbegin(), m.crend());
    EXPECT_EQ(m.find(42), m.end());
    EXPECT_FALSE(m.contains(42));
    EXPECT_EQ(m.count(42), 0u);
    EXPECT_EQ(m.lower_bound(42), m.end());
    EXPECT_EQ(m.upper_bound(42), m.end());
    EXPECT_EQ(m.equal_range(42).first, m.end());
    EXPECT_EQ(m.equal_range(42).second, m.end());
    EXPECT_FALSE(m.get(42).has_value());
    EXPECT_EQ(m.erase(42), 0u);
    EXPECT_EQ(loia::detail::BTreeDebugAccess::verify_invariants(m), 0u);

    auto [it1, ok1] = m.insert({10, 100});
    EXPECT_TRUE(ok1);
    EXPECT_EQ(it1->first, 10);
    EXPECT_EQ(it1->second, 100);
    EXPECT_EQ(m.size(), 1u);

    auto [it2, ok2] = m.insert({10, 999});
    EXPECT_FALSE(ok2);
    EXPECT_EQ(it2->second, 100);

    m[20] = 200;
    m[5] = 50;
    EXPECT_EQ(m.at(10), 100);
    EXPECT_EQ(m.at(20), 200);
    EXPECT_EQ(m.at(5), 50);
    EXPECT_EQ(*m.get(5), 50);
    EXPECT_FALSE(m.get(7).has_value());

    // Structured bindings & cross-const iterator comparison.
    std::vector<std::pair<int, int>> seen;
    for (auto &[k, v] : m) {
        seen.emplace_back(k, v);
    }
    const std::vector<std::pair<int, int>> expected{{5, 50}, {10, 100}, {20, 200}};
    EXPECT_EQ(seen, expected);

    loia::BTreeMap<int, int>::iterator mut_it = m.begin();
    loia::BTreeMap<int, int>::const_iterator const_it = mut_it;
    EXPECT_TRUE(mut_it == const_it);
    EXPECT_TRUE(const_it == mut_it);
    EXPECT_TRUE(mut_it != m.cend());
    EXPECT_TRUE(m.end() == m.cend());

    // --end() reaches max element.
    auto last = m.end();
    --last;
    EXPECT_EQ(last->first, 20);
    EXPECT_EQ(std::prev(m.end())->first, 20);
    EXPECT_EQ(std::prev(m.end(), 2)->first, 10);
    EXPECT_EQ(std::next(m.begin())->first, 10);
    EXPECT_EQ(std::next(m.rbegin())->first, 10);
    EXPECT_EQ(std::distance(m.cbegin(), m.cend()), 3);

    EXPECT_EQ(m.erase(10), 1u);
    EXPECT_FALSE(m.contains(10));
    EXPECT_EQ(m.size(), 2u);
    loia::detail::BTreeDebugAccess::verify_invariants(m);
}

TEST(BTreeMapTest, DeepTreeSplitsAndDrainAllOrders) {
    // 6,000 elements guarantees depth >= 3 even for small int/int slots (kMaxSlots = 31 -> 31*32 = 992 at depth 2).
    constexpr int kN = 6000;

    // 1. Ascending insert, descending erase.
    {
        loia::BTreeMap<int, int> m;
        for (int i = 0; i < kN; ++i) {
            auto [it, ok] = m.emplace(i, i * 3);
            ASSERT_TRUE(ok);
            ASSERT_EQ(it->first, i);
            ASSERT_EQ(it->second, i * 3);
        }
        const loia::usize depth = loia::detail::BTreeDebugAccess::verify_invariants(m);
        EXPECT_GE(depth, 3u);
        EXPECT_EQ(m.size(), static_cast<loia::usize>(kN));

        // Verify forward and reverse full traversal.
        int expect = 0;
        for (const auto &[k, v] : m) {
            ASSERT_EQ(k, expect);
            ASSERT_EQ(v, expect * 3);
            ++expect;
        }
        EXPECT_EQ(expect, kN);

        expect = kN - 1;
        for (auto rit = m.rbegin(); rit != m.rend(); ++rit) {
            ASSERT_EQ(rit->first, expect);
            ASSERT_EQ(rit->second, expect * 3);
            --expect;
        }
        EXPECT_EQ(expect, -1);

        // Erase descending all the way down to empty.
        for (int i = kN - 1; i >= 0; --i) {
            ASSERT_EQ(m.erase(i), 1u);
            if (i % 500 == 0) {
                loia::detail::BTreeDebugAccess::verify_invariants(m);
            }
        }
        EXPECT_TRUE(m.empty());
        EXPECT_EQ(loia::detail::BTreeDebugAccess::verify_invariants(m), 0u);
    }

    // 2. Descending insert, ascending erase.
    {
        loia::BTreeMap<int, int> m;
        for (int i = kN - 1; i >= 0; --i) {
            auto [it, ok] = m.insert({i, -i});
            ASSERT_TRUE(ok);
            ASSERT_EQ(it->first, i);
        }
        EXPECT_GE(loia::detail::BTreeDebugAccess::verify_invariants(m), 3u);
        for (int i = 0; i < kN; ++i) {
            ASSERT_EQ(m.erase(i), 1u);
            if (i % 500 == 0) {
                loia::detail::BTreeDebugAccess::verify_invariants(m);
            }
        }
        EXPECT_TRUE(m.empty());
    }

    // 3. Interleaved insert (evens up, odds down), random erase.
    {
        loia::BTreeMap<int, int> m;
        for (int i = 0; i < kN / 2; ++i) {
            m.emplace(2 * i, i);
            m.emplace(kN - 1 - 2 * i, i);
        }
        EXPECT_EQ(m.size(), static_cast<loia::usize>(kN));
        EXPECT_GE(loia::detail::BTreeDebugAccess::verify_invariants(m), 3u);

        std::vector<int> order(kN);
        for (int i = 0; i < kN; ++i) order[static_cast<size_t>(i)] = i;
        loia::Xoshiro256 rng(0xB7EE1234ULL);
        for (int i = kN - 1; i > 0; --i) {
            const int j = static_cast<int>(rng.uniform_u64(static_cast<loia::u64>(i + 1)));
            loia::swap(order[static_cast<size_t>(i)], order[static_cast<size_t>(j)]);
        }
        for (int idx = 0; idx < kN; ++idx) {
            ASSERT_EQ(m.erase(order[static_cast<size_t>(idx)]), 1u);
            if (idx % 400 == 0) {
                loia::detail::BTreeDebugAccess::verify_invariants(m);
            }
        }
        EXPECT_TRUE(m.empty());
        EXPECT_EQ(loia::detail::BTreeDebugAccess::verify_invariants(m), 0u);
    }
}

TEST(BTreeMapTest, TransparentLookupZeroKeyAllocation) {
    TrackedKey::constructions = 0;
    TrackedKey::str_constructions = 0;
    TrackedKey::live = 0;
    {
        loia::BTreeMap<TrackedKey, int, loia::Less> m;
        m.emplace(TrackedKey("alpha"), 1);
        m.emplace(TrackedKey("beta"), 2);
        m.emplace(TrackedKey("gamma"), 3);
        m.emplace(TrackedKey("delta"), 4);

        const int before = TrackedKey::constructions;
        const int before_str = TrackedKey::str_constructions;
        EXPECT_TRUE(m.contains(loia::StrView("beta")));
        EXPECT_FALSE(m.contains(loia::StrView("omega")));
        EXPECT_EQ(m.count(loia::StrView("gamma")), 1u);
        EXPECT_EQ(m.find(loia::StrView("delta"))->second, 4);
        EXPECT_EQ(m.at(loia::StrView("alpha")), 1);
        EXPECT_EQ(*m.get(loia::StrView("beta")), 2);
        EXPECT_EQ(m.lower_bound(loia::StrView("c"))->first.text, "delta");
        EXPECT_EQ(m.upper_bound(loia::StrView("beta"))->first.text, "delta");
        auto [lo, hi] = m.equal_range(loia::StrView("gamma"));
        EXPECT_EQ(lo->second, 3);
        EXPECT_EQ(hi, m.end());

        // try_emplace hit via StrView must NOT construct a TrackedKey.
        auto [hit_it, inserted] = m.try_emplace(loia::StrView("alpha"), 99);
        EXPECT_FALSE(inserted);
        EXPECT_EQ(hit_it->second, 1);
        EXPECT_EQ(TrackedKey::constructions, before);

        // Transparent erase must NOT construct a TrackedKey from StrView (only relocates existing keys).
        EXPECT_EQ(m.erase(loia::StrView("beta")), 1u);
        EXPECT_EQ(TrackedKey::str_constructions, before_str);
        EXPECT_FALSE(m.contains(loia::StrView("beta")));
    }
    EXPECT_EQ(TrackedKey::live, 0);

    // Default comparator on CharStringLike keys must be transparent with zero key allocations.
    TrackedCharString::constructions = 0;
    TrackedCharString::live = 0;
    {
        loia::BTreeMap<TrackedCharString, int> cm;
        cm.emplace("alpha", 1);
        cm.emplace("beta", 2);
        cm.emplace("gamma", 3);
        const int before = TrackedCharString::constructions;
        EXPECT_TRUE(cm.contains(loia::StrView("beta")));
        EXPECT_EQ(cm.find(loia::StrView("gamma"))->second, 3);
        EXPECT_EQ(cm.at("alpha"), 1);
        auto [hit, ins] = cm.try_emplace(loia::StrView("alpha"), 99);
        EXPECT_FALSE(ins);
        EXPECT_EQ(hit->second, 1);
        EXPECT_EQ(TrackedCharString::constructions, before);
    }
    EXPECT_EQ(TrackedCharString::live, 0);

    // Also test BTreeMap<loia::String, int> with StrView and const char*.
    loia::BTreeMap<loia::String, int> sm;
    sm["one"] = 1;
    sm["two"] = 2;
    sm["three"] = 3;
    EXPECT_EQ(sm.at(loia::StrView("two")), 2);
    EXPECT_EQ(sm.find("three")->second, 3);
    EXPECT_EQ(sm[loia::StrView("two")], 2);
    EXPECT_EQ(sm[loia::StrView("four")], 0);
    EXPECT_EQ(sm.size(), 4u);
}

TEST(BTreeMapTest, DefaultComparatorAndHeterogeneousArithmeticSafety) {
    // 1. BTreeMap<int, int> converting float key must not create duplicate key 3.
    {
        loia::BTreeMap<int, int> m;
        const double three_half = 3.5;
        m[3] = 1;
        m[three_half] = 2;
        EXPECT_EQ(m.size(), 1u);
        EXPECT_EQ(m.at(3), 2);
        loia::detail::BTreeDebugAccess::verify_invariants(m);
    }

    // 2. BTreeMap<float, int> with double literal 0.1 must deduplicate and find(0.1) must succeed.
    {
        loia::BTreeMap<float, int> m;
        m[0.1] = 10;
        m[0.1] = 20;
        EXPECT_EQ(m.size(), 1u);
        auto it = m.find(0.1);
        ASSERT_NE(it, m.end());
        EXPECT_EQ(it->second, 20);
        loia::detail::BTreeDebugAccess::verify_invariants(m);
    }

    // 3. Signed/unsigned lookup must convert to key_type (no negative-as-huge-unsigned corruption).
    {
        loia::BTreeMap<int, int> m({{-1, 10}, {5, 50}, {7, 70}});
        auto it = m.find(loia::usize{5});
        ASSERT_NE(it, m.end());
        EXPECT_EQ(it->first, 5);
        EXPECT_EQ(it->second, 50);

        loia::BTreeSet<int> s({-1, 5, 7});
        EXPECT_TRUE(s.contains(loia::usize{5}));
        EXPECT_NE(s.find(loia::usize{5}), s.end());
    }

    // 4. Even with explicit transparent loia::Less, arithmetic converting writes materialize K before searching.
    {
        loia::BTreeMap<int, int, loia::Less> m;
        m[3] = 1;
        m[3.5] = 2;
        EXPECT_EQ(m.size(), 1u);
        EXPECT_EQ(m.at(3), 2);

        auto [it1, ok1] = m.try_emplace(1.5, 10);
        EXPECT_TRUE(ok1);
        EXPECT_EQ(it1->first, 1);
        EXPECT_EQ(it1->second, 10);

        auto [it2, ok2] = m.try_emplace(1.9, 20);
        EXPECT_FALSE(ok2);
        EXPECT_EQ(it2->first, 1);
        EXPECT_EQ(it2->second, 10);

        auto hint_it = m.try_emplace(m.end(), 1.7, 30);
        EXPECT_EQ(hint_it->first, 1);
        EXPECT_EQ(hint_it->second, 10);

        auto [ioa_it, ioa_ins] = m.insert_or_assign(1.8, 99);
        EXPECT_FALSE(ioa_ins);
        EXPECT_EQ(ioa_it->second, 99);

        auto ioa_hint_it = m.insert_or_assign(m.end(), 3.9, 88);
        EXPECT_EQ(ioa_hint_it->first, 3);
        EXPECT_EQ(ioa_hint_it->second, 88);

        EXPECT_EQ(m.size(), 2u);
        loia::detail::BTreeDebugAccess::verify_invariants(m);
    }

    // 5. Same checks on FlatMap and FlatSet.
    {
        loia::FlatMap<int, int> fm;
        const double three_half = 3.5;
        fm[3] = 1;
        fm[three_half] = 2;
        EXPECT_EQ(fm.size(), 1u);
        EXPECT_EQ(fm.at(3), 2);

        loia::FlatMap<float, int> fmf;
        fmf[0.1] = 1;
        fmf[0.1] = 2;
        EXPECT_EQ(fmf.size(), 1u);
        ASSERT_NE(fmf.find(0.1), fmf.end());
        EXPECT_EQ(fmf.find(0.1)->second, 2);

        loia::FlatMap<int, int> fms({{-1, 1}, {5, 2}, {7, 3}});
        ASSERT_NE(fms.find(loia::usize{5}), fms.end());
        EXPECT_EQ(fms.find(loia::usize{5})->second, 2);

        loia::FlatSet<int> fs({-1, 5, 7});
        EXPECT_TRUE(fs.contains(loia::usize{5}));

        loia::FlatMap<int, int, loia::Less> fmt;
        fmt[3] = 1;
        fmt[3.5] = 2;
        EXPECT_EQ(fmt.size(), 1u);
        EXPECT_EQ(fmt.at(3), 2);
        auto [fit1, fok1] = fmt.try_emplace(1.5, 10);
        EXPECT_TRUE(fok1);
        EXPECT_EQ(fit1->first, 1);
        auto [fit2, fok2] = fmt.try_emplace(1.9, 20);
        EXPECT_FALSE(fok2);
        EXPECT_EQ(fit2->second, 10);
        auto fhit = fmt.try_emplace(fmt.end(), 1.7, 30);
        EXPECT_EQ(fhit->second, 10);
        auto [fioa, fioa_ins] = fmt.insert_or_assign(1.8, 99);
        EXPECT_FALSE(fioa_ins);
        EXPECT_EQ(fioa->second, 99);
        auto fioah = fmt.insert_or_assign(fmt.end(), 3.9, 88);
        EXPECT_EQ(fioah->second, 88);
        EXPECT_EQ(fmt.size(), 2u);
    }

    // 6. Pointer keys use KeyLess<K> delegating to loia::Less strict total order.
    {
        int a = 1;
        int b = 2;
        int c = 3;
        loia::BTreeMap<int *, int> pm;
        pm.emplace(&a, 1);
        pm.emplace(&b, 2);
        pm.emplace(&c, 3);
        EXPECT_EQ(pm.size(), 3u);
        EXPECT_EQ(pm.at(&b), 2);
        loia::FlatSet<int *> ps({&c, &a, &b, &a});
        EXPECT_EQ(ps.size(), 3u);
        EXPECT_TRUE(ps.contains(&b));
    }
}

TEST(BTreeMapTest, NonAssignableConstMemberValuesAcrossMultiLevelSplits) {
    static_assert(!loia::is_move_assignable_v<ConstMemberEntry>);
    static_assert(!loia::is_copy_assignable_v<ConstMemberEntry>);

    loia::BTreeMap<int, ConstMemberEntry> m;
    // 1000 entries forces depth >= 3 (multi-level internal splits promoting parent_median).
    for (int i = 0; i < 1000; ++i) {
        const int key = (i * 37) % 1000;
        auto [it, ok] = m.try_emplace(key, key, key * 10);
        ASSERT_TRUE(ok);
        ASSERT_EQ(it->first, key);
        ASSERT_EQ(it->second.id, key);
        ASSERT_EQ(it->second.v, key * 10);
    }
    EXPECT_EQ(m.size(), 1000u);
    EXPECT_GE(loia::detail::BTreeDebugAccess::verify_invariants(m), 3u);

    int expected = 0;
    for (const auto &[k, val] : m) {
        ASSERT_EQ(k, expected);
        ASSERT_EQ(val.id, expected);
        ASSERT_EQ(val.v, expected * 10);
        ++expected;
    }
    EXPECT_EQ(expected, 1000);

    for (int i = 0; i < 1000; i += 2) {
        ASSERT_EQ(m.erase(i), 1u);
    }
    EXPECT_EQ(m.size(), 500u);
    loia::detail::BTreeDebugAccess::verify_invariants(m);
}

TEST(BTreeMapTest, ForeignPairAndStdPairInsertAndEmplace) {
    // BTreeMap
    {
        loia::BTreeMap<int, int> m;
        ForeignPair fp{1, 10};
        auto [it1, ok1] = m.insert(fp);
        EXPECT_TRUE(ok1);
        EXPECT_EQ(it1->second, 10);
        auto [it2, ok2] = m.insert(ForeignPair{2, 20});
        EXPECT_TRUE(ok2);
        EXPECT_EQ(it2->second, 20);
        auto [it3, ok3] = m.emplace(ForeignPair{3, 30});
        EXPECT_TRUE(ok3);
        EXPECT_EQ(it3->second, 30);
        auto it4 = m.insert(m.end(), ForeignPair{4, 40});
        EXPECT_EQ(it4->second, 40);
        auto it5 = m.emplace_hint(m.end(), ForeignPair{5, 50});
        EXPECT_EQ(it5->second, 50);

        std::pair<const int, int> sp{6, 60};
        auto [it6, ok6] = m.insert(sp);
        EXPECT_TRUE(ok6);
        EXPECT_EQ(it6->second, 60);
        auto [it7, ok7] = m.emplace(std::pair<int, int>{7, 70});
        EXPECT_TRUE(ok7);
        EXPECT_EQ(it7->second, 70);
        EXPECT_EQ(m.size(), 7u);

        loia::BTreeMap<int, loia::Box<int>> bm;
        auto [bit1, bok1] = bm.insert(ForeignBoxPair{1, loia::make_box<int>(111)});
        EXPECT_TRUE(bok1);
        EXPECT_EQ(*bit1->second, 111);
        auto [bit2, bok2] = bm.emplace(std::pair<const int, loia::Box<int>>{2, loia::make_box<int>(222)});
        EXPECT_TRUE(bok2);
        EXPECT_EQ(*bit2->second, 222);
    }

    // BTreeMultiMap
    {
        loia::BTreeMultiMap<int, int> mm;
        mm.insert(ForeignPair{1, 10});
        mm.emplace(ForeignPair{1, 20});
        mm.insert(mm.end(), std::pair<const int, int>{1, 30});
        mm.emplace_hint(mm.end(), std::pair<int, int>{2, 40});
        EXPECT_EQ(mm.size(), 4u);
        EXPECT_EQ(mm.count(1), 3u);
    }

    // FlatMap
    {
        loia::FlatMap<int, int> fm;
        ForeignPair fp{1, 10};
        auto [it1, ok1] = fm.insert(fp);
        EXPECT_TRUE(ok1);
        EXPECT_EQ(it1->second, 10);
        auto [it2, ok2] = fm.emplace(ForeignPair{2, 20});
        EXPECT_TRUE(ok2);
        EXPECT_EQ(it2->second, 20);
        auto it3 = fm.insert(fm.end(), std::pair<const int, int>{3, 30});
        EXPECT_EQ(it3->second, 30);
        auto it4 = fm.emplace_hint(fm.end(), std::pair<int, int>{4, 40});
        EXPECT_EQ(it4->second, 40);
        EXPECT_EQ(fm.size(), 4u);

        loia::FlatMap<int, loia::Box<int>> fbm;
        auto [bit1, bok1] = fbm.insert(ForeignBoxPair{1, loia::make_box<int>(111)});
        EXPECT_TRUE(bok1);
        EXPECT_EQ(*bit1->second, 111);
        auto [bit2, bok2] = fbm.emplace(std::pair<const int, loia::Box<int>>{2, loia::make_box<int>(222)});
        EXPECT_TRUE(bok2);
        EXPECT_EQ(*bit2->second, 222);
    }
}

TEST(BTreeMapTest, MoveOnlySelfRefAliasingAndSelfContainedCopy) {
    // Move-only Box<int> across multi-level splits and erasures.
    {
        loia::BTreeMap<int, loia::Box<int>> m;
        for (int i = 0; i < 600; ++i) {
            auto [it, ok] = m.try_emplace(i, loia::make_box<int>(i * 10));
            ASSERT_TRUE(ok);
            ASSERT_EQ(*it->second, i * 10);
        }
        // Existing key: try_emplace must NOT move-from the Box argument!
        auto spare = loia::make_box<int>(777);
        auto [hit, ok] = m.try_emplace(50, loia::move(spare));
        EXPECT_FALSE(ok);
        EXPECT_EQ(*hit->second, 500);
        EXPECT_NE(spare.get(), nullptr);
        EXPECT_EQ(*spare, 777);

        // Hinted try_emplace & 1-arg try_emplace (on default-constructible Box? Box isn't default-constructible; test on int map below).
        auto hint_it = m.try_emplace(m.end(), 1000, loia::make_box<int>(10000));
        EXPECT_EQ(*hint_it->second, 10000);

        for (int i = 0; i < 600; i += 2) {
            ASSERT_EQ(m.erase(i), 1u);
        }
        loia::detail::BTreeDebugAccess::verify_invariants(m);
        EXPECT_EQ(m.size(), 301u);

        loia::BTreeMap<int, loia::Box<int>> m2 = loia::move(m);
        EXPECT_TRUE(m.empty());
        EXPECT_EQ(m2.size(), 301u);
        EXPECT_EQ(*m2.at(1000), 10000);
    }

    // Non-trivially-relocatable SelfRefVal across splits, borrows, and merges.
    SelfRefVal::live_count = 0;
    {
        loia::BTreeMap<int, SelfRefVal> m;
        for (int i = 0; i < 500; ++i) {
            m.emplace(i, i * 2);
        }
        loia::detail::BTreeDebugAccess::verify_invariants(m);
        for (const auto &[k, v] : m) {
            ASSERT_TRUE(v.valid());
            ASSERT_EQ(v.value, k * 2);
        }
        for (int i = 0; i < 500; i += 3) {
            m.erase(i);
        }
        for (const auto &[k, v] : m) {
            ASSERT_TRUE(v.valid());
            ASSERT_EQ(v.value, k * 2);
        }
        loia::BTreeMap<int, SelfRefVal> copy(m);
        EXPECT_EQ(copy, m);
        m.clear();
        EXPECT_TRUE(m.empty());

        loia::BTreeSet<SelfRefVal> sref_set;
        for (int i = 100; i >= 0; --i) {
            sref_set.emplace(i);
        }
        EXPECT_EQ(sref_set.size(), 101u);
        for (const auto &v : sref_set) {
            ASSERT_TRUE(v.valid());
        }
    }
    EXPECT_EQ(SelfRefVal::live_count, 0);

    // Aliasing insert_or_assign across splits (mirrors flatmaptest.cpp:921).
    {
        loia::BTreeMap<int, loia::String> m;
        m.insert_or_assign(10, loia::String("payload-that-exceeds-sso-capacity-for-heap-allocation"));
        for (int i = 0; i < 500; ++i) {
            auto [it, inserted] = m.insert_or_assign(1000 + i, m.at(10));
            ASSERT_TRUE(inserted);
            ASSERT_EQ(it->second, "payload-that-exceeds-sso-capacity-for-heap-allocation");
        }
        // Overwrite existing key with aliased value from another key.
        auto [it, inserted] = m.insert_or_assign(1005, m.at(10));
        EXPECT_FALSE(inserted);
        EXPECT_EQ(it->second, "payload-that-exceeds-sso-capacity-for-heap-allocation");
        loia::detail::BTreeDebugAccess::verify_invariants(m);
    }

    // Indirect self-contained copy & move assignment (no UAF, exact live count == 0).
    ArcBTreeNode::live = 0;
    {
        loia::BTreeMap<int, loia::Arc<ArcBTreeNode>> top;
        {
            auto child = loia::make_arc<ArcBTreeNode>(2);
            child->children.emplace(99, loia::make_arc<ArcBTreeNode>(3));
            auto root = loia::make_arc<ArcBTreeNode>(1);
            root->children.emplace(1, child);
            top.emplace(0, root);
        }
        EXPECT_EQ(ArcBTreeNode::live, 3);

        // Copy-assign from nested map owned only by top!
        top = top.at(0)->children;
        EXPECT_EQ(top.size(), 1u);
        EXPECT_TRUE(top.contains(1));
        EXPECT_EQ(ArcBTreeNode::live, 2);

        // Move-assign from nested map owned only by top!
        top = loia::move(top.at(1)->children);
        EXPECT_EQ(top.size(), 1u);
        EXPECT_TRUE(top.contains(99));
        EXPECT_EQ(ArcBTreeNode::live, 1);
    }
    EXPECT_EQ(ArcBTreeNode::live, 0);
}

TEST(BTreeMapTest, HintsRangeOpsMergeInheritanceAndComparators) {
    // Array ctor, from_span, range ctor, 1-arg try_emplace, hinted try_emplace/emplace_hint/insert_or_assign.
    loia::BTreeMap<int, int> m({{3, 30}, {1, 10}, {2, 20}});
    EXPECT_EQ(m.size(), 3u);
    EXPECT_EQ(m.at(1), 10);
    EXPECT_EQ(m.at(2), 20);
    EXPECT_EQ(m.at(3), 30);

    auto [it_def, ok_def] = m.try_emplace(4);
    EXPECT_TRUE(ok_def);
    EXPECT_EQ(it_def->second, 0);

    auto it_h1 = m.try_emplace(m.end(), 5);
    EXPECT_EQ(it_h1->first, 5);
    EXPECT_EQ(it_h1->second, 0);

    auto it_h2 = m.try_emplace(m.end(), 6, 60);
    EXPECT_EQ(it_h2->second, 60);

    auto it_h3 = m.emplace_hint(m.begin(), 0, 1);
    EXPECT_EQ(it_h3->first, 0);
    EXPECT_EQ(it_h3->second, 1);

    auto it_ioa = m.insert_or_assign(m.find(2), 2, 222);
    EXPECT_EQ(it_ioa->second, 222);

    // Erase range & erase_if.
    auto after_range = m.erase(m.find(2), m.find(5));
    EXPECT_EQ(after_range->first, 5);
    EXPECT_EQ(m.size(), 4u); // 0, 1, 5, 6

    const loia::usize removed = m.erase_if([](const auto &kv) { return kv.first % 2 == 1; });
    EXPECT_EQ(removed, 2u);  // 1, 5
    EXPECT_EQ(m.size(), 2u); // 0, 6

    // Merge.
    loia::BTreeMap<int, int> src({{0, 999}, {7, 70}, {8, 80}});
    m.merge(src);
    EXPECT_EQ(m.size(), 4u);
    EXPECT_EQ(m.at(0), 1); // existing kept
    EXPECT_EQ(m.at(7), 70);
    EXPECT_EQ(m.at(8), 80);
    EXPECT_EQ(src.size(), 1u);
    EXPECT_TRUE(src.contains(0));

    // Comparisons.
    loia::BTreeMap<int, int> eq_copy(m);
    EXPECT_EQ(m, eq_copy);
    EXPECT_FALSE(m != eq_copy);
    eq_copy[8] = 81;
    EXPECT_TRUE(m < eq_copy);
    EXPECT_TRUE(m <= eq_copy);
    EXPECT_TRUE(eq_copy > m);
    EXPECT_TRUE(eq_copy >= m);

    // Public & private inheritance.
    DerivedBTreeMap dm({{2, 20}, {1, 10}});
    EXPECT_EQ(dm.at(1), 10);
    PrivateBTreeMultiMap pm;
    pm.emplace(5, 1);
    pm.emplace(5, 2);
    EXPECT_EQ(pm.size(), 2u);
    EXPECT_EQ(pm.cbegin()->second, 1);
    EXPECT_EQ(pm.crbegin()->second, 2);

    // Custom std::greater comparator.
    loia::BTreeMap<double, int, std::greater<double>> gm;
    gm.emplace(1.5, 1);
    gm.emplace(3.5, 3);
    gm.emplace(2.5, 2);
    auto git = gm.begin();
    EXPECT_DOUBLE_EQ((git++)->first, 3.5);
    EXPECT_DOUBLE_EQ((git++)->first, 2.5);
    EXPECT_DOUBLE_EQ((git++)->first, 1.5);
    EXPECT_EQ(git, gm.end());
}

TEST(BTreeSetTest, DeepTreeAndFunctionPointerComparator) {
    loia::BTreeSet<int> s;
    for (int i = 0; i < 6000; ++i) {
        auto [it, ok] = s.insert(i);
        ASSERT_TRUE(ok);
        ASSERT_EQ(*it, i);
    }
    EXPECT_GE(loia::detail::BTreeDebugAccess::verify_invariants(s), 3u);

    // std::set_difference interop.
    loia::BTreeSet<int> a({1, 2, 3, 4, 5});
    loia::BTreeSet<int> b({2, 4, 6});
    std::vector<int> diff;
    std::set_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(diff));
    EXPECT_EQ(diff, (std::vector<int>{1, 3, 5}));

    // Function-pointer comparator passed to ctor.
    loia::BTreeSet<int, bool (*)(int, int)> desc(&rev_int_cmp);
    for (int v : {3, 1, 4, 1, 5, 9, 2}) {
        desc.insert(v);
    }
    std::vector<int> got(desc.begin(), desc.end());
    EXPECT_EQ(got, (std::vector<int>{9, 5, 4, 3, 2, 1}));

    // Erase range & drain.
    auto next_it = s.erase(s.lower_bound(1000), s.upper_bound(4999));
    EXPECT_EQ(*next_it, 5000);
    EXPECT_EQ(s.size(), 2000u);
    loia::detail::BTreeDebugAccess::verify_invariants(s);
    s.erase(s.begin(), s.end());
    EXPECT_TRUE(s.empty());
    EXPECT_EQ(loia::detail::BTreeDebugAccess::verify_invariants(s), 0u);
}

TEST(BTreeMultiTest, DuplicateOrderingAndMultiLevelOperations) {
    loia::BTreeMultiMap<int, int> mm;
    // Insert 5,000 entries across only 50 distinct keys -> 100 duplicates per key, depth >= 3!
    for (int seq = 0; seq < 5000; ++seq) {
        const int key = (seq * 17) % 50;
        auto it = mm.emplace(key, seq);
        ASSERT_EQ(it->first, key);
        ASSERT_EQ(it->second, seq);
    }
    EXPECT_EQ(mm.size(), 5000u);
    EXPECT_GE(loia::detail::BTreeDebugAccess::verify_invariants(mm), 3u);

    // Verify FIFO insertion order preserved for EVERY key!
    for (int k = 0; k < 50; ++k) {
        EXPECT_EQ(mm.count(k), 100u);
        auto [lo, hi] = mm.equal_range(k);
        int prev_seq = -1;
        int cnt = 0;
        for (auto it = lo; it != hi; ++it) {
            ASSERT_EQ(it->first, k);
            ASSERT_GT(it->second, prev_seq);
            prev_seq = it->second;
            ++cnt;
        }
        EXPECT_EQ(cnt, 100);
    }

    // Erase all matching keys for half the keys.
    for (int k = 0; k < 50; k += 2) {
        EXPECT_EQ(mm.erase(k), 100u);
        EXPECT_EQ(mm.count(k), 0u);
    }
    EXPECT_EQ(mm.size(), 2500u);
    loia::detail::BTreeDebugAccess::verify_invariants(mm);

    // Verify remaining keys still preserve exact insertion order.
    for (int k = 1; k < 50; k += 2) {
        auto [lo, hi] = mm.equal_range(k);
        int prev_seq = -1;
        for (auto it = lo; it != hi; ++it) {
            ASSERT_GT(it->second, prev_seq);
            prev_seq = it->second;
        }
    }

    // BTreeMultiSet basic & erase(key).
    loia::BTreeMultiSet<int> ms({5, 1, 5, 3, 5, 1});
    EXPECT_EQ(ms.size(), 6u);
    EXPECT_EQ(ms.count(5), 3u);
    EXPECT_EQ(ms.count(1), 2u);
    EXPECT_EQ(ms.erase(5), 3u);
    EXPECT_EQ(ms.size(), 3u);
    EXPECT_EQ(std::vector<int>(ms.begin(), ms.end()), (std::vector<int>{1, 1, 3}));
    loia::detail::BTreeDebugAccess::verify_invariants(ms);
}

TEST(BTreeMapTest, RandomizedOracleFuzz20kOps) {
    loia::BTreeMap<int, int> dut;
    std::map<int, int> ref;
    loia::Xoshiro256 rng(0xC0FFEE12345678ULL);

    constexpr int kKeyRange = 800;
    constexpr int kOps = 20000;

    for (int step = 0; step < kOps; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(100));
        const int key = static_cast<int>(rng.uniform_u64(kKeyRange));
        const int val = step;

        if (op < 30) {
            // insert
            auto [d_it, d_ok] = dut.insert({key, val});
            auto [r_it, r_ok] = ref.insert({key, val});
            ASSERT_EQ(d_ok, r_ok);
            ASSERT_EQ(d_it->first, r_it->first);
            ASSERT_EQ(d_it->second, r_it->second);
        } else if (op < 45) {
            // insert_or_assign
            auto [d_it, d_ok] = dut.insert_or_assign(key, val);
            auto [r_it, r_ok] = ref.insert_or_assign(key, val);
            ASSERT_EQ(d_ok, r_ok);
            ASSERT_EQ(d_it->second, r_it->second);
        } else if (op < 55) {
            // try_emplace (with hint half the time)
            if (op % 2 == 0) {
                auto d_hint = dut.lower_bound(key + static_cast<int>(rng.uniform_u64(3)) - 1);
                auto d_it = dut.try_emplace(d_hint, key, val);
                auto [r_it, r_ok] = ref.try_emplace(key, val);
                (void) r_ok;
                ASSERT_EQ(d_it->first, r_it->first);
                ASSERT_EQ(d_it->second, r_it->second);
            } else {
                auto [d_it, d_ok] = dut.try_emplace(key, val);
                auto [r_it, r_ok] = ref.try_emplace(key, val);
                ASSERT_EQ(d_ok, r_ok);
                ASSERT_EQ(d_it->second, r_it->second);
            }
        } else if (op < 75) {
            // erase by key
            ASSERT_EQ(dut.erase(key), ref.erase(key));
        } else if (op < 88) {
            // erase by iterator & verify returned next iterator!
            auto d_it = dut.lower_bound(key);
            auto r_it = ref.lower_bound(key);
            ASSERT_EQ(d_it == dut.end(), r_it == ref.end());
            if (d_it != dut.end()) {
                auto d_next = dut.erase(d_it);
                auto r_next = ref.erase(r_it);
                ASSERT_EQ(d_next == dut.end(), r_next == ref.end());
                if (d_next != dut.end()) {
                    ASSERT_EQ(d_next->first, r_next->first);
                    ASSERT_EQ(d_next->second, r_next->second);
                }
            }
        } else if (op < 94) {
            // lower_bound / upper_bound / equal_range / find / get
            auto d_lb = dut.lower_bound(key);
            auto r_lb = ref.lower_bound(key);
            ASSERT_EQ(d_lb == dut.end(), r_lb == ref.end());
            if (d_lb != dut.end()) ASSERT_EQ(d_lb->first, r_lb->first);

            auto d_ub = dut.upper_bound(key);
            auto r_ub = ref.upper_bound(key);
            ASSERT_EQ(d_ub == dut.end(), r_ub == ref.end());
            if (d_ub != dut.end()) ASSERT_EQ(d_ub->first, r_ub->first);

            auto d_get = dut.get(key);
            auto r_f = ref.find(key);
            ASSERT_EQ(d_get.has_value(), r_f != ref.end());
            if (d_get.has_value()) ASSERT_EQ(*d_get, r_f->second);
        } else if (op < 98) {
            // range erase
            const int hi_key = key + static_cast<int>(rng.uniform_u64(10));
            auto d_next = dut.erase(dut.lower_bound(key), dut.upper_bound(hi_key));
            auto r_next = ref.erase(ref.lower_bound(key), ref.upper_bound(hi_key));
            ASSERT_EQ(d_next == dut.end(), r_next == ref.end());
            if (d_next != dut.end()) ASSERT_EQ(d_next->first, r_next->first);
        } else {
            // copy + compare
            loia::BTreeMap<int, int> snap(dut);
            ASSERT_EQ(snap, dut);
        }

        ASSERT_EQ(dut.size(), ref.size());
        if (step % 500 == 0) {
            loia::detail::BTreeDebugAccess::verify_invariants(dut);
            auto d_it = dut.begin();
            auto r_it = ref.begin();
            for (; r_it != ref.end(); ++d_it, ++r_it) {
                ASSERT_NE(d_it, dut.end());
                ASSERT_EQ(d_it->first, r_it->first);
                ASSERT_EQ(d_it->second, r_it->second);
            }
            ASSERT_EQ(d_it, dut.end());
        }
    }

    loia::detail::BTreeDebugAccess::verify_invariants(dut);
    auto d_rit = dut.rbegin();
    auto r_rit = ref.rbegin();
    for (; r_rit != ref.rend(); ++d_rit, ++r_rit) {
        ASSERT_NE(d_rit, dut.rend());
        ASSERT_EQ(d_rit->first, r_rit->first);
        ASSERT_EQ(d_rit->second, r_rit->second);
    }
    ASSERT_EQ(d_rit, dut.rend());
}

TEST(BTreeMultiTest, RandomizedOracleFuzz20kOps) {
    loia::BTreeMultiMap<int, int> dut;
    std::multimap<int, int> ref;
    loia::Xoshiro256 rng(0xFEEDFACE98765432ULL);

    constexpr int kKeyRange = 200;
    constexpr int kOps = 20000;

    for (int step = 0; step < kOps; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(100));
        const int key = static_cast<int>(rng.uniform_u64(kKeyRange));
        const int val = step;

        if (op < 55) {
            auto d_it = dut.emplace(key, val);
            auto r_it = ref.emplace(key, val);
            ASSERT_EQ(d_it->first, r_it->first);
            ASSERT_EQ(d_it->second, r_it->second);
        } else if (op < 72) {
            // Erase single entry at lower_bound and verify returned next iterator.
            auto d_it = dut.lower_bound(key);
            auto r_it = ref.lower_bound(key);
            ASSERT_EQ(d_it == dut.end(), r_it == ref.end());
            if (d_it != dut.end()) {
                ASSERT_EQ(d_it->second, r_it->second);
                auto d_next = dut.erase(d_it);
                auto r_next = ref.erase(r_it);
                ASSERT_EQ(d_next == dut.end(), r_next == ref.end());
                if (d_next != dut.end()) {
                    ASSERT_EQ(d_next->first, r_next->first);
                    ASSERT_EQ(d_next->second, r_next->second);
                }
            }
        } else if (op < 85) {
            // Erase ALL matching keys.
            ASSERT_EQ(dut.erase(key), ref.erase(key));
        } else if (op < 95) {
            // Check equal_range and count.
            ASSERT_EQ(dut.count(key), ref.count(key));
            auto [d_lo, d_hi] = dut.equal_range(key);
            auto [r_lo, r_hi] = ref.equal_range(key);
            while (r_lo != r_hi) {
                ASSERT_NE(d_lo, d_hi);
                ASSERT_EQ(d_lo->first, r_lo->first);
                ASSERT_EQ(d_lo->second, r_lo->second);
                ++d_lo;
                ++r_lo;
            }
            ASSERT_EQ(d_lo, d_hi);
        } else {
            // Range erase.
            const int hi_key = key + static_cast<int>(rng.uniform_u64(5));
            auto d_next = dut.erase(dut.lower_bound(key), dut.upper_bound(hi_key));
            auto r_next = ref.erase(ref.lower_bound(key), ref.upper_bound(hi_key));
            ASSERT_EQ(d_next == dut.end(), r_next == ref.end());
            if (d_next != dut.end()) {
                ASSERT_EQ(d_next->first, r_next->first);
                ASSERT_EQ(d_next->second, r_next->second);
            }
        }

        ASSERT_EQ(dut.size(), ref.size());
        if (step % 500 == 0) {
            loia::detail::BTreeDebugAccess::verify_invariants(dut);
            auto d_it = dut.begin();
            auto r_it = ref.begin();
            for (; r_it != ref.end(); ++d_it, ++r_it) {
                ASSERT_NE(d_it, dut.end());
                ASSERT_EQ(d_it->first, r_it->first);
                ASSERT_EQ(d_it->second, r_it->second);
            }
            ASSERT_EQ(d_it, dut.end());
        }
    }
    loia::detail::BTreeDebugAccess::verify_invariants(dut);
}

TEST(FlatSetTest, SortedDeduplicationBoundsAndReverseIterators) {
    loia::FlatSet<int> s({7, 1, 5, 2, 5, 1, 9});
    EXPECT_EQ(s.size(), 5u);
    EXPECT_FALSE(s.empty());
    EXPECT_EQ(s.front(), 1);
    EXPECT_EQ(s.back(), 9);
    EXPECT_EQ(std::vector<int>(s.begin(), s.end()), (std::vector<int>{1, 2, 5, 7, 9}));
    EXPECT_EQ(std::vector<int>(s.rbegin(), s.rend()), (std::vector<int>{9, 7, 5, 2, 1}));

    // Random-access reverse iterator arithmetic.
    auto rb = s.rbegin();
    EXPECT_EQ(rb[0], 9);
    EXPECT_EQ(rb[2], 5);
    EXPECT_EQ(*(rb + 4), 1);
    EXPECT_EQ(s.rend() - s.rbegin(), 5);
    EXPECT_TRUE(s.rbegin() < s.rend());

    // Bounds & lookup.
    EXPECT_TRUE(s.contains(5));
    EXPECT_FALSE(s.contains(4));
    EXPECT_EQ(s.count(5), 1u);
    EXPECT_EQ(s.count(4), 0u);
    EXPECT_EQ(*s.lower_bound(4), 5);
    EXPECT_EQ(*s.upper_bound(5), 7);
    auto [lo, hi] = s.equal_range(5);
    EXPECT_EQ(*lo, 5);
    EXPECT_EQ(*hi, 7);

    // Hinted insert & deduplication.
    auto hit_dup = s.emplace_hint(s.find(5), 5);
    EXPECT_EQ(*hit_dup, 5);
    EXPECT_EQ(s.size(), 5u);
    auto ins_ok = s.emplace_hint(s.find(5), 4);
    EXPECT_EQ(*ins_ok, 4);
    EXPECT_EQ(s.size(), 6u);

    // Erase by key, iterator, range, erase_if.
    EXPECT_EQ(s.erase(4), 1u);
    EXPECT_EQ(s.erase(999), 0u);
    auto next_it = s.erase(s.find(2), s.find(7));
    EXPECT_EQ(*next_it, 7);
    EXPECT_EQ(std::vector<int>(s.begin(), s.end()), (std::vector<int>{1, 7, 9}));
    EXPECT_EQ(s.erase_if([](int x) { return x > 5; }), 2u);
    EXPECT_EQ(std::vector<int>(s.begin(), s.end()), (std::vector<int>{1}));

    s.reserve(64);
    EXPECT_GE(s.capacity(), 64u);
    s.shrink_to_fit();
    EXPECT_EQ(s.capacity(), 1u);

    // Transparent lookup with zero TrackedKey constructions.
    TrackedKey::constructions = 0;
    TrackedKey::str_constructions = 0;
    TrackedKey::live = 0;
    {
        loia::FlatSet<TrackedKey, loia::Less> ts;
        ts.emplace("charlie");
        ts.emplace("alpha");
        ts.emplace("bravo");
        const int before = TrackedKey::constructions;
        const int before_str = TrackedKey::str_constructions;
        EXPECT_TRUE(ts.contains(loia::StrView("bravo")));
        EXPECT_FALSE(ts.contains(loia::StrView("zulu")));
        EXPECT_EQ(ts.find(loia::StrView("alpha"))->text, "alpha");
        EXPECT_EQ(TrackedKey::constructions, before);
        EXPECT_EQ(ts.erase(loia::StrView("bravo")), 1u);
        EXPECT_EQ(TrackedKey::str_constructions, before_str);
        EXPECT_EQ(ts, ts);
    }
    EXPECT_EQ(TrackedKey::live, 0);

    // Function-pointer comparator.
    loia::FlatSet<int, bool (*)(int, int)> desc(&rev_int_cmp);
    int vals[] = {3, 1, 4, 1, 5};
    desc.insert(vals, vals + 5);
    EXPECT_EQ(std::vector<int>(desc.begin(), desc.end()), (std::vector<int>{5, 4, 3, 1}));
}

TEST(FlatMapTest, FullApiMoveOnlyAliasingAndOracle) {
    loia::FlatMap<loia::String, int> m;
    m["b"] = 2;
    m["a"] = 1;
    m["c"] = 3;
    EXPECT_EQ(m.size(), 3u);
    EXPECT_EQ(m.front().first, "a");
    EXPECT_EQ(m.back().first, "c");
    EXPECT_EQ(m.at(loia::StrView("b")), 2);
    EXPECT_EQ(*m.get(loia::StrView("c")), 3);
    EXPECT_FALSE(m.get(loia::StrView("missing")).has_value());

    // Hinted try_emplace & insert_or_assign.
    auto it1 = m.try_emplace(m.end(), loia::StrView("d"), 4);
    EXPECT_EQ(it1->first, "d");
    EXPECT_EQ(it1->second, 4);
    auto it2 = m.insert_or_assign(m.find("b"), loia::StrView("b"), 22);
    EXPECT_EQ(it2->second, 22);

    // Aliasing insert_or_assign across reallocations.
    loia::FlatMap<int, loia::String> am;
    am.insert_or_assign(10, loia::String("long-string-forcing-heap-allocation-for-aliasing-test"));
    for (int i = 0; i < 200; ++i) {
        auto [it, ins] = am.insert_or_assign(100 + i, am.at(10));
        ASSERT_TRUE(ins);
        ASSERT_EQ(it->second, "long-string-forcing-heap-allocation-for-aliasing-test");
    }

    // Move-only Box<int> values.
    {
        loia::FlatMap<int, loia::Box<int>> bm;
        for (int i = 50; i >= 0; --i) {
            auto [it, ok] = bm.try_emplace(i, loia::make_box<int>(i * 3));
            ASSERT_TRUE(ok);
            ASSERT_EQ(*it->second, i * 3);
        }
        auto spare = loia::make_box<int>(999);
        auto [hit, ok] = bm.try_emplace(25, loia::move(spare));
        EXPECT_FALSE(ok);
        EXPECT_EQ(*hit->second, 75);
        EXPECT_NE(spare.get(), nullptr);
        EXPECT_EQ(*spare, 999);

        loia::FlatMap<int, loia::Box<int>> bm2 = loia::move(bm);
        EXPECT_TRUE(bm.empty());
        EXPECT_EQ(bm2.size(), 51u);
        EXPECT_EQ(*bm2.at(50), 150);
    }

    // Self-contained copy & move assignment.
    ArcFlatNode::live = 0;
    {
        loia::FlatMap<int, loia::Arc<ArcFlatNode>> top;
        {
            auto child = loia::make_arc<ArcFlatNode>(2);
            child->children.emplace(7, loia::make_arc<ArcFlatNode>(3));
            auto root = loia::make_arc<ArcFlatNode>(1);
            root->children.emplace(1, child);
            top.emplace(0, root);
        }
        EXPECT_EQ(ArcFlatNode::live, 3);

        top = top.at(0)->children;
        EXPECT_EQ(ArcFlatNode::live, 2);
        top = loia::move(top.at(1)->children);
        EXPECT_EQ(ArcFlatNode::live, 1);
        EXPECT_TRUE(top.contains(7));
    }
    EXPECT_EQ(ArcFlatNode::live, 0);

    // SelfRefVal non-trivially-relocatable stability.
    SelfRefVal::live_count = 0;
    {
        loia::FlatMap<int, SelfRefVal> sm;
        for (int i = 100; i >= 0; --i) {
            sm.emplace(i, i);
        }
        for (const auto &[k, v] : sm) {
            ASSERT_TRUE(v.valid());
            ASSERT_EQ(v.value, k);
        }
        sm.erase(sm.find(20), sm.find(80));
        for (const auto &[k, v] : sm) {
            ASSERT_TRUE(v.valid());
            ASSERT_EQ(v.value, k);
        }
    }
    EXPECT_EQ(SelfRefVal::live_count, 0);

    // Comparisons & swap.
    loia::FlatMap<int, int> f1({{1, 10}, {2, 20}});
    loia::FlatMap<int, int> f2({{1, 10}, {2, 25}});
    EXPECT_TRUE(f1 < f2);
    EXPECT_TRUE(f1 <= f2);
    EXPECT_TRUE(f2 > f1);
    EXPECT_TRUE(f2 >= f1);
    EXPECT_TRUE(f1 != f2);
    loia::swap(f1, f2);
    EXPECT_EQ(f1.at(2), 25);
    EXPECT_EQ(f2.at(2), 20);

    // Randomized oracle vs std::map.
    loia::FlatMap<int, int> dut;
    std::map<int, int> ref;
    loia::Xoshiro256 rng(0x1234ABCD5678ULL);
    for (int step = 0; step < 4000; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(100));
        const int k = static_cast<int>(rng.uniform_u64(150));
        if (op < 40) {
            auto [d_it, d_ok] = dut.insert({k, step});
            auto [r_it, r_ok] = ref.insert({k, step});
            ASSERT_EQ(d_ok, r_ok);
            ASSERT_EQ(d_it->second, r_it->second);
        } else if (op < 60) {
            auto [d_it, d_ok] = dut.insert_or_assign(k, step);
            auto [r_it, r_ok] = ref.insert_or_assign(k, step);
            ASSERT_EQ(d_ok, r_ok);
            ASSERT_EQ(d_it->second, r_it->second);
        } else if (op < 85) {
            ASSERT_EQ(dut.erase(k), ref.erase(k));
        } else {
            auto d_lb = dut.lower_bound(k);
            auto r_lb = ref.lower_bound(k);
            ASSERT_EQ(d_lb == dut.end(), r_lb == ref.end());
            if (d_lb != dut.end()) ASSERT_EQ(d_lb->first, r_lb->first);
        }
        ASSERT_EQ(dut.size(), ref.size());
    }
    auto d_it = dut.begin();
    auto r_it = ref.begin();
    for (; r_it != ref.end(); ++d_it, ++r_it) {
        ASSERT_EQ(d_it->first, r_it->first);
        ASSERT_EQ(d_it->second, r_it->second);
    }
    ASSERT_EQ(d_it, dut.end());
}

#if defined(__cpp_exceptions)
struct ThrowOnCopy {
    static inline int live = 0;
    static inline int copies_left = -1;
    int value = 0;

    explicit ThrowOnCopy(int v = 0) noexcept : value(v) { ++live; }

    ThrowOnCopy(const ThrowOnCopy &o) : value(o.value) {
        if (copies_left == 0) throw 1;
        if (copies_left > 0) --copies_left;
        ++live;
    }

    ThrowOnCopy(ThrowOnCopy &&o) noexcept : value(o.value) { ++live; }

    ThrowOnCopy &operator=(const ThrowOnCopy &o) {
        if (copies_left == 0) throw 1;
        if (copies_left > 0) --copies_left;
        value = o.value;
        return *this;
    }

    ThrowOnCopy &operator=(ThrowOnCopy &&o) noexcept {
        value = o.value;
        return *this;
    }

    ~ThrowOnCopy() noexcept { --live; }
};

TEST(BTreeMapTest, ExceptionSafeDeepCopyUnwind) {
    ThrowOnCopy::live = 0;
    ThrowOnCopy::copies_left = -1;
    {
        loia::BTreeMap<int, ThrowOnCopy> src;
        for (int i = 0; i < 400; ++i) {
            src.try_emplace(i, i);
        }
        EXPECT_EQ(ThrowOnCopy::live, 400);

        // Throw partway through deep copy across multiple internal & leaf nodes.
        ThrowOnCopy::copies_left = 137;
        bool caught = false;
        try {
            loia::BTreeMap<int, ThrowOnCopy> dst(src);
            (void) dst;
        } catch (int) {
            caught = true;
        }
        EXPECT_TRUE(caught);
        EXPECT_EQ(ThrowOnCopy::live, 400);

        // Strong guarantee on copy assignment.
        loia::BTreeMap<int, ThrowOnCopy> existing;
        existing.try_emplace(1, 11);
        existing.try_emplace(2, 22);
        ThrowOnCopy::copies_left = 80;
        caught = false;
        try {
            existing = src;
        } catch (int) {
            caught = true;
        }
        EXPECT_TRUE(caught);
        EXPECT_EQ(existing.size(), 2u);
        EXPECT_EQ(existing.at(1).value, 11);
        EXPECT_EQ(existing.at(2).value, 22);
        EXPECT_EQ(ThrowOnCopy::live, 402);
    }
    EXPECT_EQ(ThrowOnCopy::live, 0);
}

struct ThrowOnMove {
    static inline int live = 0;
    static inline int moves_left = -1;
    int value = 0;

    explicit ThrowOnMove(int v = 0) noexcept : value(v) { ++live; }

    ThrowOnMove(const ThrowOnMove &o) noexcept : value(o.value) { ++live; }

    ThrowOnMove(ThrowOnMove &&o) : value(o.value) {
        if (moves_left == 0) throw 2;
        if (moves_left > 0) --moves_left;
        ++live;
    }

    ThrowOnMove &operator=(const ThrowOnMove &o) noexcept {
        value = o.value;
        return *this;
    }

    ThrowOnMove &operator=(ThrowOnMove &&o) {
        if (moves_left == 0) throw 2;
        if (moves_left > 0) --moves_left;
        value = o.value;
        return *this;
    }

    ~ThrowOnMove() noexcept { --live; }
};

struct ThrowingMoveComp {
    static inline bool throw_on_move_ctor = false;
    static inline int cmp_throws_left = -1;

    ThrowingMoveComp() noexcept = default;
    ThrowingMoveComp(const ThrowingMoveComp &) noexcept = default;
    ThrowingMoveComp &operator=(const ThrowingMoveComp &) noexcept = default;

    ThrowingMoveComp(ThrowingMoveComp &&) {
        if (throw_on_move_ctor) throw 3;
    }

    ThrowingMoveComp &operator=(ThrowingMoveComp &&) noexcept = default;

    bool operator()(int a, int b) const {
        if (cmp_throws_left == 0) throw 4;
        if (cmp_throws_left > 0) --cmp_throws_left;
        return a < b;
    }
};

static_assert(!loia::is_nothrow_move_constructible_v<loia::BTreeMap<int, int, ThrowingMoveComp>>);
static_assert(!loia::is_nothrow_move_assignable_v<loia::BTreeMap<int, int, ThrowingMoveComp>>);
static_assert(!loia::is_nothrow_move_constructible_v<loia::FlatMap<int, int, ThrowingMoveComp>>);
static_assert(!loia::is_nothrow_move_assignable_v<loia::FlatMap<int, int, ThrowingMoveComp>>);

TEST(BTreeMapTest, ExceptionSafeMiddleInsertSplitsMoveAndMerge) {
    // 1. Throwing move constructor during middle insert & multi-level splits: zero leaks, zero dead holes.
    ThrowOnMove::live = 0;
    ThrowOnMove::moves_left = -1;
    for (int budget = 0; budget < 40; ++budget) {
        {
            loia::BTreeMap<int, ThrowOnMove> m;
            ThrowOnMove::moves_left = -1;
            for (int i = 0; i < 60; ++i) {
                m.try_emplace(i * 2, i);
            }
            ThrowOnMove::moves_left = budget;
            try {
                for (int i = 0; i < 60; ++i) {
                    m.try_emplace(i * 2 + 1, i + 1000);
                }
            } catch (int) {}
            ThrowOnMove::moves_left = -1;
            // Verify iterator count matches size() and destructor cleans everything with zero UB/leaks.
            loia::usize walked = 0;
            for (auto it = m.begin(); it != m.end(); ++it) {
                ++walked;
            }
            EXPECT_EQ(walked, m.size());
        }
        EXPECT_EQ(ThrowOnMove::live, 0);
    }
    // Deep multi-level internal/root split throws with ThrowOnMove.
    for (int budget = 0; budget < 50; ++budget) {
        {
            loia::BTreeMap<int, ThrowOnMove> m;
            ThrowOnMove::moves_left = -1;
            for (int i = 0; i < 300; ++i) {
                m.try_emplace(i * 2, i);
            }
            ThrowOnMove::moves_left = budget;
            try {
                for (int i = 0; i < 200; ++i) {
                    m.try_emplace(i * 2 + 1, i + 5000);
                }
            } catch (int) {}
            ThrowOnMove::moves_left = -1;
            loia::usize walked = 0;
            for (auto it = m.begin(); it != m.end(); ++it) {
                ++walked;
            }
            EXPECT_EQ(walked, m.size());
        }
        EXPECT_EQ(ThrowOnMove::live, 0);
    }

    // 2. Throwing comparator move ctor in BTree move constructor must not leak other's nodes!
    ThrowOnMove::live = 0;
    ThrowOnMove::moves_left = -1;
    ThrowingMoveComp::cmp_throws_left = -1;
    ThrowingMoveComp::throw_on_move_ctor = false;
    {
        loia::BTreeMap<int, ThrowOnMove, ThrowingMoveComp> src;
        for (int i = 0; i < 50; ++i) {
            src.try_emplace(i, i);
        }
        EXPECT_EQ(ThrowOnMove::live, 50);

        ThrowingMoveComp::throw_on_move_ctor = true;
        bool caught = false;
        try {
            loia::BTreeMap<int, ThrowOnMove, ThrowingMoveComp> dst(loia::move(src));
            (void) dst;
        } catch (int) {
            caught = true;
        }
        ThrowingMoveComp::throw_on_move_ctor = false;
        EXPECT_TRUE(caught);
        EXPECT_EQ(src.size(), 50u);
        EXPECT_EQ(ThrowOnMove::live, 50);
    }
    EXPECT_EQ(ThrowOnMove::live, 0);

    // 3. Throwing comparator during BTreeMap::merge and BTreeMultiMap::merge must never lose entries!
    ThrowingMoveComp::cmp_throws_left = -1;
    ThrowingMoveComp::throw_on_move_ctor = false;
    {
        loia::BTreeMap<int, int, ThrowingMoveComp> dst;
        loia::BTreeMap<int, int, ThrowingMoveComp> src;
        for (int i = 0; i < 40; i += 2) dst.emplace(i, i * 10);
        for (int i = 1; i < 40; i += 2) src.emplace(i, i * 10);

        ThrowingMoveComp::cmp_throws_left = 15;
        bool caught = false;
        try {
            dst.merge(src);
        } catch (int) {
            caught = true;
        }
        ThrowingMoveComp::cmp_throws_left = -1;
        EXPECT_TRUE(caught);
        EXPECT_EQ(dst.size() + src.size(), 40u);
        for (int i = 0; i < 40; ++i) {
            const bool in_dst = dst.contains(i);
            const bool in_src = src.contains(i);
            EXPECT_NE(in_dst, in_src);
        }
        loia::detail::BTreeDebugAccess::verify_invariants(dst);
        loia::detail::BTreeDebugAccess::verify_invariants(src);
    }
    {
        loia::BTreeMultiMap<int, int, ThrowingMoveComp> dst;
        loia::BTreeMultiMap<int, int, ThrowingMoveComp> src;
        for (int i = 0; i < 20; ++i) dst.emplace(i, i);
        for (int i = 0; i < 20; ++i) src.emplace(i, i + 100);

        ThrowingMoveComp::cmp_throws_left = 15;
        bool caught = false;
        try {
            dst.merge(src);
        } catch (int) {
            caught = true;
        }
        ThrowingMoveComp::cmp_throws_left = -1;
        EXPECT_TRUE(caught);
        EXPECT_EQ(dst.size() + src.size(), 40u);
        loia::detail::BTreeDebugAccess::verify_invariants(dst);
        loia::detail::BTreeDebugAccess::verify_invariants(src);
    }

    // 4. FlatSet / FlatMap range insert strong exception safety on throwing comparator or copy.
    {
        loia::FlatSet<int, ThrowingMoveComp> fs;
        int raw[] = {5, 1, 5, 3, 2, 4, 1};
        ThrowingMoveComp::cmp_throws_left = 3;
        bool caught = false;
        try {
            fs.insert(raw, raw + 7);
        } catch (int) {
            caught = true;
        }
        ThrowingMoveComp::cmp_throws_left = -1;
        EXPECT_TRUE(caught);
        EXPECT_TRUE(fs.empty());
    }
    {
        loia::FlatMap<int, int, ThrowingMoveComp> fm;
        loia::Pair<int, int> raw[] = {{5, 50}, {1, 10}, {5, 55}, {3, 30}, {2, 20}};
        ThrowingMoveComp::cmp_throws_left = 3;
        bool caught = false;
        try {
            fm.insert(raw, raw + 5);
        } catch (int) {
            caught = true;
        }
        ThrowingMoveComp::cmp_throws_left = -1;
        EXPECT_TRUE(caught);
        EXPECT_TRUE(fm.empty());
    }
    {
        ThrowOnCopy::live = 0;
        ThrowOnCopy::copies_left = -1;
        loia::Pair<int, ThrowOnCopy> raw[] = {{3, ThrowOnCopy(30)}, {1, ThrowOnCopy(10)}, {2, ThrowOnCopy(20)}};
        loia::FlatMap<int, ThrowOnCopy> fm;
        ThrowOnCopy::copies_left = 2;
        bool caught = false;
        try {
            fm.insert(raw, raw + 3);
        } catch (int) {
            caught = true;
        }
        ThrowOnCopy::copies_left = -1;
        EXPECT_TRUE(caught);
        EXPECT_TRUE(fm.empty());
    }
    EXPECT_EQ(ThrowOnCopy::live, 0);
}
#endif

} // namespace
