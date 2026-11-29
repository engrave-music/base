#include <base/expected.h>
#include <base/optional.h>
#include <gtest/gtest.h>

namespace {

struct Counter {
    static inline int alive = 0;
    static inline int copies = 0;
    static inline int moves = 0;

    int value;

    explicit Counter(int v = 0) : value(v) { ++alive; }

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

// Constexpr evaluation checks.
constexpr int constexpr_optional_checks() {
    base::Optional<int> a;
    base::Optional<int> b = 21;
    auto c = b.transform([](int x) { return x * 2; }).and_then([](int x) { return base::Optional<int>(x + 5); }).or_else([] {
        return base::Optional<int>(0);
    });
    auto d = a.or_else([] { return base::Optional<int>(7); });
    return c.value_or(-1) + d.value_or(-1);
}

static_assert(constexpr_optional_checks() == 54);

constexpr int constexpr_expected_checks() {
    base::Expected<int, int> ok(10);
    base::Expected<int, int> err(base::Unexpected(3));
    auto r1 = ok.transform([](int x) { return x + 4; }).and_then([](int x) { return base::Expected<int, int>(x * 2); });
    auto r2 = err.or_else([](int e) { return base::Expected<int, int>(e * 10); });
    base::Expected<void, int> vok;
    auto r3 = vok.transform([] { return 5; });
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

} // namespace
