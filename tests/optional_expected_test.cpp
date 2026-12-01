#include <base/expected.h>
#include <base/optional.h>
#include <base/string.h>
#include <gtest/gtest.h>

namespace {

struct Counter {
    static inline int alive = 0;
    static inline int copies = 0;
    static inline int moves = 0;

    int value;

    explicit Counter(int v = 0) noexcept : value(v) { ++alive; }

    Counter(const Counter &o) : value(o.value) {
        ++alive;
        ++copies;
    }

    Counter(Counter &&o) noexcept : value(o.value) {
        o.value = -1;
        ++alive;
        ++moves;
    }

    Counter &operator=(const Counter &o) {
        value = o.value;
        ++copies;
        return *this;
    }

    Counter &operator=(Counter &&o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~Counter() { --alive; }

    friend bool operator==(const Counter &a, const Counter &b) = default;

    static void reset() {
        alive = 0;
        copies = 0;
        moves = 0;
    }
};

struct MoveOnlyTracked {
    static inline int alive = 0;
    int id;

    explicit MoveOnlyTracked(int i) : id(i) { ++alive; }

    MoveOnlyTracked(const MoveOnlyTracked &) = delete;
    MoveOnlyTracked &operator=(const MoveOnlyTracked &) = delete;

    MoveOnlyTracked(MoveOnlyTracked &&o) noexcept : id(base::exchange(o.id, -1)) { ++alive; }

    MoveOnlyTracked &operator=(MoveOnlyTracked &&o) noexcept {
        id = base::exchange(o.id, -1);
        return *this;
    }

    ~MoveOnlyTracked() { --alive; }
};

struct Immovable {
    int a;
    int b;

    constexpr Immovable(int x, int y) : a(x), b(y) {}

    Immovable(const Immovable &) = delete;
    Immovable(Immovable &&) = delete;
    Immovable &operator=(const Immovable &) = delete;
    Immovable &operator=(Immovable &&) = delete;
};

struct NonTrivialDefault {
    int x;

    constexpr NonTrivialDefault() noexcept : x(42) {}

    constexpr explicit NonTrivialDefault(int v) noexcept : x(v) {}
};

static_assert(!base::is_trivially_default_constructible_v<NonTrivialDefault>);
static_assert(base::is_trivially_copyable_v<NonTrivialDefault>);

struct NoDefault {
    int x;

    NoDefault() = delete;

    constexpr explicit NoDefault(int v) noexcept : x(v) {}
};

struct ThrowingCopyNothrowMove {
    static inline int alive = 0;
    static inline int throws_on_copy = 0;
    static inline int throws_on_value = 0;

    int value;

    explicit ThrowingCopyNothrowMove(int v) : value(v) {
        if (throws_on_value) {
            throw 1;
        }
        ++alive;
    }

    ThrowingCopyNothrowMove(const ThrowingCopyNothrowMove &o) : value(o.value) {
        if (throws_on_copy) {
            throw 2;
        }
        ++alive;
    }

    ThrowingCopyNothrowMove(ThrowingCopyNothrowMove &&o) noexcept : value(base::exchange(o.value, -1)) { ++alive; }

    ThrowingCopyNothrowMove &operator=(const ThrowingCopyNothrowMove &o) {
        if (throws_on_copy) {
            throw 3;
        }
        value = o.value;
        return *this;
    }

    ThrowingCopyNothrowMove &operator=(ThrowingCopyNothrowMove &&o) noexcept {
        value = base::exchange(o.value, -1);
        return *this;
    }

    ThrowingCopyNothrowMove &operator=(int v) {
        if (throws_on_value) {
            throw 4;
        }
        value = v;
        return *this;
    }

    ~ThrowingCopyNothrowMove() { --alive; }

    static void reset() {
        alive = 0;
        throws_on_copy = 0;
        throws_on_value = 0;
    }
};

struct ThrowingCopyAndMove {
    int value = 0;

    ThrowingCopyAndMove() = default;

    explicit ThrowingCopyAndMove(int v) : value(v) {}

    ThrowingCopyAndMove(const ThrowingCopyAndMove &o) : value(o.value) {}

    ThrowingCopyAndMove(ThrowingCopyAndMove &&o) : value(o.value) {}

    ThrowingCopyAndMove &operator=(const ThrowingCopyAndMove &o) {
        value = o.value;
        return *this;
    }

    ThrowingCopyAndMove &operator=(ThrowingCopyAndMove &&o) {
        value = o.value;
        return *this;
    }
};

// NullOptT must not be default-constructible.
static_assert(!base::is_default_constructible_v<base::NullOptT>);

// LWG 3836: Optional<bool> and Expected<bool, E> must not convert from other Optional/Expected via operator bool.
static_assert(!base::is_constructible_v<base::Optional<bool>, base::Optional<int>>);
static_assert(!base::is_constructible_v<base::Optional<bool>, const base::Optional<int> &>);
static_assert(!base::is_constructible_v<base::Optional<const bool>, base::Optional<int>>);
static_assert(base::is_constructible_v<base::Optional<bool>, bool>);
static_assert(base::is_constructible_v<base::Optional<bool>, int>);

static_assert(!base::is_constructible_v<base::Expected<bool, int>, base::Expected<int, int>>);
static_assert(!base::is_constructible_v<base::Expected<bool, int>, const base::Expected<int, int> &>);
static_assert(!base::is_constructible_v<base::Expected<bool, int>, base::Expected<void, int>>);
static_assert(!base::is_constructible_v<base::Expected<const bool, int>, base::Expected<int, int>>);
static_assert(base::is_constructible_v<base::Expected<bool, int>, bool>);

// Expected::emplace supports nothrow-constructible types directly and throwing-constructible types
// with nothrow move via staging (keeping strong exception safety); under exceptions, types with
// neither nothrow ctor nor nothrow move are constrained out.
template <class Exp, class... Args>
concept CanEmplace = requires(Exp &e, Args &&...args) { e.emplace(base::forward<Args>(args)...); };

static_assert(CanEmplace<base::Expected<ThrowingCopyNothrowMove, int>, int>);
static_assert(CanEmplace<base::Expected<base::String, int>, const char *>);
static_assert(CanEmplace<base::Expected<Counter, int>, int>);
#if defined(__cpp_exceptions)
static_assert(!CanEmplace<base::Expected<ThrowingCopyAndMove, int>, int>);
#endif

// Expected assignment is deleted when cross-alternative staging cannot be made exception-safe without try/catch.
static_assert(!base::is_copy_assignable_v<base::Expected<ThrowingCopyAndMove, int>>);
static_assert(!base::is_move_assignable_v<base::Expected<ThrowingCopyAndMove, int>>);
static_assert(base::is_copy_assignable_v<base::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);
static_assert(base::is_move_assignable_v<base::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);

// Triviality & special member preservation static_asserts.
static_assert(base::is_trivially_copyable_v<base::Optional<int>>);
static_assert(base::is_trivially_destructible_v<base::Optional<int>>);
static_assert(base::is_trivially_copy_constructible_v<base::Optional<int>>);
static_assert(base::is_trivially_move_constructible_v<base::Optional<int>>);
static_assert(base::is_trivially_copy_assignable_v<base::Optional<int>>);
static_assert(base::is_trivially_move_assignable_v<base::Optional<int>>);

static_assert(!base::is_trivially_copyable_v<base::Optional<Counter>>);
static_assert(!base::is_copy_constructible_v<base::Optional<MoveOnlyTracked>>);
static_assert(!base::is_copy_assignable_v<base::Optional<MoveOnlyTracked>>);
static_assert(base::is_move_constructible_v<base::Optional<MoveOnlyTracked>>);
static_assert(base::is_move_assignable_v<base::Optional<MoveOnlyTracked>>);
static_assert(!base::is_copy_constructible_v<base::Optional<Immovable>>);
static_assert(!base::is_move_constructible_v<base::Optional<Immovable>>);

static_assert(base::is_trivially_copyable_v<base::Expected<int, int>>);
static_assert(base::is_trivially_destructible_v<base::Expected<int, int>>);
static_assert(base::is_trivially_copyable_v<base::Expected<void, int>>);
static_assert(base::is_trivially_destructible_v<base::Expected<void, int>>);
static_assert(!base::is_trivially_copyable_v<base::Expected<Counter, int>>);
static_assert(!base::is_trivially_copyable_v<base::Expected<int, Counter>>);
static_assert(!base::is_copy_constructible_v<base::Expected<MoveOnlyTracked, int>>);
static_assert(base::is_move_constructible_v<base::Expected<MoveOnlyTracked, int>>);
static_assert(!base::is_copy_constructible_v<base::Expected<void, MoveOnlyTracked>>);
static_assert(base::is_move_constructible_v<base::Expected<void, MoveOnlyTracked>>);

consteval int consteval_optional_mutations() {
    // int: emplace, operator=, swap, reset, opt = {}.
    base::Optional<int> oi;
    oi.emplace(10);
    oi = 20;
    base::Optional<int> oi2;
    oi.swap(oi2);
    if (oi.has_value() || !oi2.has_value() || *oi2 != 20) return -1;
    oi2 = {};
    if (oi2.has_value()) return -2;

    // NonTrivialDefault: emplace, operator=, swap, reset, opt = {}.
    base::Optional<NonTrivialDefault> on;
    on.emplace(7);
    if (!on || on->x != 7) return -3;
    on = NonTrivialDefault(11);
    base::Optional<NonTrivialDefault> on2;
    on.swap(on2);
    if (on.has_value() || !on2 || on2->x != 11) return -4;
    on.emplace(19);
    on.swap(on2);
    if (on->x != 11 || on2->x != 19) return -5;
    on = {};
    if (on.has_value()) return -6;

    // NoDefault: emplace & swap from empty.
    base::Optional<NoDefault> nd;
    nd.emplace(5);
    base::Optional<NoDefault> nd2;
    nd.swap(nd2);
    if (nd.has_value() || !nd2 || nd2->x != 5) return -7;

    return on2->x + nd2->x;
}

static_assert(consteval_optional_mutations() == 24);

consteval int consteval_expected_mutations() {
    base::Expected<int, int> ei(base::unexpect, 3);
    ei.emplace(10);
    if (!ei || *ei != 10) return -1;
    ei = base::Unexpected(4);
    if (ei || ei.error() != 4) return -2;
    ei = 15;
    if (!ei || *ei != 15) return -3;

    base::Expected<NonTrivialDefault, NonTrivialDefault> en(base::unexpect, 2);
    en.emplace(9);
    if (!en || en->x != 9) return -4;
    en = base::Unexpected(NonTrivialDefault(6));
    if (en || en.error().x != 6) return -5;
    en = NonTrivialDefault(12);
    if (!en || en->x != 12) return -6;

    base::Expected<void, NonTrivialDefault> ev;
    ev = base::Unexpected(NonTrivialDefault(8));
    if (ev || ev.error().x != 8) return -7;
    ev.emplace();
    if (!ev) return -8;

    return *ei + en->x;
}

static_assert(consteval_expected_mutations() == 27);

// Constexpr evaluation checks.
constexpr int constexpr_optional_checks() {
    base::Optional<int> a;
    base::Optional<int> b = 21;
    const base::Optional<int> cb = 3;
    auto c = b.transform([](int x) { return x * 2; }).and_then([](int x) { return base::Optional<int>(x + 5); }).or_else([] {
        return base::Optional<int>(0);
    });
    auto d = a.or_else([] { return base::Optional<int>(7); });
    const int deref_sum = *b + *cb + *base::Optional<int>(4) + *static_cast<const base::Optional<int> &&>(cb);
    if (deref_sum != 31) return -1;
    if (a.value_or_else([] { return 11; }) != 11) return -2;
    if (b.value_or_else([] { return 99; }) != 21) return -3;
    auto taken = b.take();
    if (!taken || *taken != 21 || b.has_value()) return -4;
    if (b.take().has_value()) return -5;
    return c.value_or(-1) + d.value_or(-1);
}

static_assert(constexpr_optional_checks() == 54);

constexpr int constexpr_expected_checks() {
    base::Expected<int, int> ok(10);
    const base::Expected<int, int> cok(2);
    base::Expected<int, int> err(base::Unexpected(3));
    auto r1 = ok.transform([](int x) { return x + 4; }).and_then([](int x) { return base::Expected<int, int>(x * 2); });
    auto r2 = err.or_else([](int e) { return base::Expected<int, int>(e * 10); });
    base::Expected<void, int> vok;
    *vok;
    auto r3 = vok.transform([] { return 5; });
    const int deref_sum = *ok + *cok + *base::Expected<int, int>(4) + *static_cast<const base::Expected<int, int> &&>(cok);
    if (deref_sum != 18) return -1;
    if (ok.ok() != 10 || ok.err().has_value()) return -2;
    if (err.ok().has_value() || err.err() != 3) return -3;
    if (err.value_or_else([](int e) { return e * 4; }) != 12) return -4;
    if (err.value_or_else([] { return 99; }) != 99) return -5;
    if (ok.value_or_else([](int) { return -1; }) != 10) return -6;
    if (vok.err().has_value()) return -7;
    base::Expected<void, int> verr(base::unexpect, 7);
    if (verr.err() != 7) return -8;

    base::Expected<int, int> sw_a(10);
    base::Expected<int, int> sw_b(base::unexpect, 20);
    base::swap(sw_a, sw_b);
    if (sw_a.has_value() || sw_a.error() != 20 || !sw_b.has_value() || *sw_b != 10) return -9;
    base::swap(vok, verr);
    if (vok.has_value() || vok.error() != 7 || !verr.has_value()) return -10;
    return r1.value() + r2.value() + r3.value();
}

static_assert(constexpr_expected_checks() == 63);

TEST(OptionalTest, LifetimeCountingAndTransitions) {
    Counter::reset();
    {
        base::Optional<Counter> a;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a, base::nullopt);
        EXPECT_EQ(Counter::alive, 0);

        a.emplace(10);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(Counter::alive, 1);

        // Copy engaged -> engaged and empty -> engaged.
        base::Optional<Counter> b = a;
        EXPECT_EQ(b->value, 10);
        EXPECT_EQ(a, b);
        EXPECT_EQ(Counter::alive, 2);
        EXPECT_EQ(Counter::copies, 1);

        a.emplace(20);
        EXPECT_EQ(a->value, 20);
        EXPECT_NE(a, b);
        EXPECT_EQ(Counter::alive, 2);

        b = a;
        EXPECT_EQ(b->value, 20);
        EXPECT_EQ(a, b);
        EXPECT_EQ(Counter::alive, 2);
        EXPECT_EQ(Counter::copies, 2);

        // Move into empty optional increments moves without copying.
        base::Optional<Counter> moved = base::move(b);
        EXPECT_TRUE(moved.has_value());
        EXPECT_EQ(moved->value, 20);
        EXPECT_EQ(Counter::moves, 1);
        EXPECT_EQ(Counter::alive, 3);
        moved.reset();
        EXPECT_EQ(Counter::alive, 2);

        // Self-assignment must be safe.
        auto *self = &b;
        b = *self;
        EXPECT_EQ(b->value, -1);
        EXPECT_EQ(Counter::alive, 2);

        // Assign empty over engaged destroys active value.
        base::Optional<Counter> empty;
        b = empty;
        EXPECT_FALSE(b.has_value());
        EXPECT_EQ(Counter::alive, 1);

        // Swap engaged with empty.
        a.swap(b);
        EXPECT_FALSE(a.has_value());
        EXPECT_TRUE(b.has_value());
        EXPECT_EQ(b->value, 20);
        EXPECT_EQ(Counter::alive, 1);
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(OptionalTest, MoveOnlyImmovableAndMonadic) {
    MoveOnlyTracked::alive = 0;
    {
        base::Optional<MoveOnlyTracked> m(base::in_place, 42);
        EXPECT_EQ(MoveOnlyTracked::alive, 1);
        base::Optional<MoveOnlyTracked> m2 = base::move(m);
        EXPECT_TRUE(m2.has_value());
        EXPECT_EQ(m2->id, 42);
        EXPECT_EQ(MoveOnlyTracked::alive, 2);

        auto res = base::move(m2).and_then([](MoveOnlyTracked &&x) { return base::Optional<int>(x.id * 2); }).transform([](int v) {
            return v + 1;
        });
        EXPECT_EQ(res, 85);

        base::Optional<Immovable> imm(base::in_place, 3, 4);
        EXPECT_EQ(imm->a, 3);
        EXPECT_EQ(imm->b, 4);
        imm.emplace(7, 8);
        EXPECT_EQ(imm->a, 7);
        EXPECT_EQ(imm->b, 8);
    }
    EXPECT_EQ(MoveOnlyTracked::alive, 0);
}

TEST(ExpectedTest, ValueAndErrorTransitionsAndLifetime) {
    Counter::reset();
    {
        base::Expected<Counter, Counter> a(base::in_place, 10);
        base::Expected<Counter, Counter> e(base::unexpect, 99);
        EXPECT_TRUE(a.has_value());
        EXPECT_FALSE(e.has_value());
        EXPECT_EQ(a.value().value, 10);
        EXPECT_EQ(e.error().value, 99);
        EXPECT_EQ(Counter::alive, 2);

        // Value -> error transition destroys old value and constructs error.
        a = e;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 99);
        EXPECT_EQ(Counter::alive, 2);

        // Error -> value transition via emplace.
        a.emplace(55);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 55);
        EXPECT_EQ(Counter::alive, 2);

        // Value -> error via Unexpected assignment.
        a = base::Unexpected(Counter(77));
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 77);
        EXPECT_EQ(Counter::alive, 2);

        EXPECT_EQ(a.value_or(Counter(5)).value, 5);
        EXPECT_EQ(a.error_or(Counter(0)).value, 77);
        EXPECT_FALSE(a.ok().has_value());
        EXPECT_EQ(a.err()->value, 77);

        // Expected::emplace with non-nothrow base::String and swap across value/error.
        base::Expected<base::String, int> sexp(base::unexpect, 404);
        sexp.emplace("hello-long-heap-string-exceeding-23-bytes");
        EXPECT_TRUE(sexp.has_value());
        EXPECT_EQ(*sexp, "hello-long-heap-string-exceeding-23-bytes");
        base::Expected<base::String, int> sexp2(base::unexpect, 500);
        base::swap(sexp, sexp2);
        EXPECT_FALSE(sexp.has_value());
        EXPECT_EQ(sexp.error(), 500);
        EXPECT_TRUE(sexp2.has_value());
        EXPECT_EQ(*sexp2, "hello-long-heap-string-exceeding-23-bytes");
        EXPECT_EQ(base::move(sexp2).ok(), base::String("hello-long-heap-string-exceeding-23-bytes"));
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(ExpectedTest, VoidSpecializationAndMonadic) {
    Counter::reset();
    {
        base::Expected<void, Counter> ok;
        EXPECT_TRUE(ok.has_value());
        ok.value();
        *ok;
        EXPECT_EQ(Counter::alive, 0);

        base::Expected<void, Counter> fail(base::unexpect, 404);
        EXPECT_FALSE(fail.has_value());
        EXPECT_EQ(fail.error().value, 404);
        EXPECT_EQ(Counter::alive, 1);

        auto t1 = ok.transform([] { return 12; });
        EXPECT_TRUE(t1.has_value());
        EXPECT_EQ(*t1, 12);

        auto t2 = fail.transform([] { return 12; });
        EXPECT_FALSE(t2.has_value());
        EXPECT_EQ(t2.error().value, 404);

        auto te = fail.transform_error([](const Counter &c) { return c.value * 2; });
        EXPECT_FALSE(te.has_value());
        EXPECT_EQ(te.error(), 808);

        int side_effect = 0;
        auto vchain = ok.and_then([&]() -> base::Expected<void, Counter> {
            side_effect = 1;
            return {};
        });
        EXPECT_TRUE(vchain.has_value());
        EXPECT_EQ(side_effect, 1);

        auto recovered = fail.or_else([](const Counter &) -> base::Expected<void, int> { return {}; });
        EXPECT_TRUE(recovered.has_value());

        fail.emplace();
        EXPECT_TRUE(fail.has_value());
        EXPECT_EQ(Counter::alive, 1); // t2 still holds Counter(404)
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(OptionalTest, EmptyBraceAssignmentResetsScalarsAndClasses) {
    base::Optional<int> oi = 5;
    EXPECT_TRUE(oi.has_value());
    oi = {};
    EXPECT_FALSE(oi.has_value());
    oi = 42;
    EXPECT_TRUE(oi.has_value());
    EXPECT_EQ(*oi, 42);

    base::Optional<double> od = 3.5;
    od = {};
    EXPECT_FALSE(od.has_value());

    int x = 1;
    base::Optional<int *> op = &x;
    op = {};
    EXPECT_FALSE(op.has_value());

    struct NonScalarAgg {
        int a = 9;
    };

    base::Optional<NonScalarAgg> oa = NonScalarAgg{3};
    oa = {};
    EXPECT_FALSE(oa.has_value());

    base::Optional<NonTrivialDefault> oc = NonTrivialDefault(7);
    oc = {};
    EXPECT_FALSE(oc.has_value());
}

TEST(ExpectedTest, ExceptionSafeCrossAlternativeAssignmentNoDoubleDestroy) {
    ThrowingCopyNothrowMove::reset();
    {
        base::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove> a(base::in_place, 10);
        base::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove> e(base::unexpect, 99);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 2);

        // T -> E copy assignment throws during E copy construction: old T must stay alive and intact.
        ThrowingCopyNothrowMove::throws_on_copy = 1;
        EXPECT_THROW(a = e, int);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 2);

        // E -> T copy assignment throws during T copy construction: old E must stay alive and intact.
        EXPECT_THROW(e = a, int);
        EXPECT_FALSE(e.has_value());
        EXPECT_EQ(e.error().value, 99);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 2);

        // T -> E via const Unexpected assignment throws: old T stays alive.
        ThrowingCopyNothrowMove::throws_on_copy = 0;
        base::Unexpected<ThrowingCopyNothrowMove> uerr(base::in_place, 77);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);
        ThrowingCopyNothrowMove::throws_on_copy = 1;
        EXPECT_THROW(a = uerr, int);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);

        // E -> T via value assignment throws: old E stays alive.
        ThrowingCopyNothrowMove::throws_on_copy = 0;
        ThrowingCopyNothrowMove::throws_on_value = 1;
        EXPECT_THROW(e = 123, int);
        EXPECT_FALSE(e.has_value());
        EXPECT_EQ(e.error().value, 99);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);

        // Non-throwing cross-alternative assignment succeeds cleanly after failed attempts.
        ThrowingCopyNothrowMove::throws_on_value = 0;
        a = e;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 99);
        e = 55;
        EXPECT_TRUE(e.has_value());
        EXPECT_EQ(e->value, 55);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);

        // Throwing emplace preserves old value/error without double-destroy.
        ThrowingCopyNothrowMove::throws_on_value = 1;
        EXPECT_THROW(a.emplace(123), int);
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 99);
        EXPECT_THROW(e.emplace(456), int);
        EXPECT_TRUE(e.has_value());
        EXPECT_EQ(e->value, 55);
        ThrowingCopyNothrowMove::throws_on_value = 0;
        a.emplace(88);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 88);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);
    }
    EXPECT_EQ(ThrowingCopyNothrowMove::alive, 0);
}

} // namespace
