#include <gtest/gtest.h>
#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/string.h>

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

    MoveOnlyTracked(MoveOnlyTracked &&o) noexcept : id(loia::exchange(o.id, -1)) { ++alive; }

    MoveOnlyTracked &operator=(MoveOnlyTracked &&o) noexcept {
        id = loia::exchange(o.id, -1);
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

static_assert(!loia::is_trivially_default_constructible_v<NonTrivialDefault>);
static_assert(loia::is_trivially_copyable_v<NonTrivialDefault>);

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

    ThrowingCopyNothrowMove(ThrowingCopyNothrowMove &&o) noexcept : value(loia::exchange(o.value, -1)) { ++alive; }

    ThrowingCopyNothrowMove &operator=(const ThrowingCopyNothrowMove &o) {
        if (throws_on_copy) {
            throw 3;
        }
        value = o.value;
        return *this;
    }

    ThrowingCopyNothrowMove &operator=(ThrowingCopyNothrowMove &&o) noexcept {
        value = loia::exchange(o.value, -1);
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

struct BaseRef {
    int base_val = 1;
};

struct DerivedRef : BaseRef {
    int derived_val = 2;
};

struct IncompleteRefTarget;

struct NonRelocError {
    int code = 0;
    int *self = &code;

    explicit NonRelocError(int c) noexcept : code(c), self(&code) {}

    NonRelocError(const NonRelocError &o) noexcept : code(o.code), self(&code) {}

    NonRelocError(NonRelocError &&o) noexcept : code(o.code), self(&code) {}

    NonRelocError &operator=(const NonRelocError &o) noexcept {
        code = o.code;
        self = &code;
        return *this;
    }

    NonRelocError &operator=(NonRelocError &&o) noexcept {
        code = o.code;
        self = &code;
        return *this;
    }

    ~NonRelocError() = default;
};

static_assert(!loia::TriviallyRelocatable<NonRelocError>);

// NullOptT must not be default-constructible.
static_assert(!loia::is_default_constructible_v<loia::NullOptT>);

// Optional<bool> and Expected<bool, E> block truthiness conversion at compile time.
template <class T>
concept CanBoolConvert = requires(const T &x) { static_cast<bool>(x); };

static_assert(!CanBoolConvert<loia::Optional<bool>>);
static_assert(!CanBoolConvert<loia::Optional<const bool>>);
static_assert(!CanBoolConvert<loia::Optional<bool &>>);
static_assert(!CanBoolConvert<loia::Optional<const bool &>>);
static_assert(CanBoolConvert<loia::Optional<int>>);
static_assert(CanBoolConvert<loia::Optional<int &>>);

static_assert(!CanBoolConvert<loia::Expected<bool, int>>);
static_assert(!CanBoolConvert<loia::Expected<const bool, int>>);
static_assert(!CanBoolConvert<loia::Expected<bool &, int>>);
static_assert(!CanBoolConvert<loia::Expected<const bool &, int>>);
static_assert(CanBoolConvert<loia::Expected<int, int>>);
static_assert(CanBoolConvert<loia::Expected<int &, int>>);
static_assert(CanBoolConvert<loia::Expected<void, int>>);

// Non-void Expected<T, E> and Expected<T &, E> are not default-constructible; Expected<void, E> is.
static_assert(!loia::is_default_constructible_v<loia::Expected<int, int>>);
static_assert(!loia::is_default_constructible_v<loia::Expected<int &, int>>);
static_assert(loia::is_default_constructible_v<loia::Expected<void, int>>);

// LWG 3836: Optional<bool> and Expected<bool, E> must not convert from other Optional/Expected via operator bool.
static_assert(!loia::is_constructible_v<loia::Optional<bool>, loia::Optional<int>>);
static_assert(!loia::is_constructible_v<loia::Optional<bool>, const loia::Optional<int> &>);
static_assert(!loia::is_constructible_v<loia::Optional<const bool>, loia::Optional<int>>);
static_assert(loia::is_constructible_v<loia::Optional<bool>, bool>);
static_assert(loia::is_constructible_v<loia::Optional<bool>, int>);

static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, loia::Expected<int, int>>);
static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, const loia::Expected<int, int> &>);
static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, loia::Expected<void, int>>);
static_assert(!loia::is_constructible_v<loia::Expected<const bool, int>, loia::Expected<int, int>>);
static_assert(loia::is_constructible_v<loia::Expected<bool, int>, bool>);

// Optional<T &> layout, triviality, relocatability, and anti-dangling constraints.
static_assert(sizeof(loia::Optional<int &>) == sizeof(void *));
static_assert(sizeof(loia::Optional<const int &>) == sizeof(void *));
static_assert(sizeof(loia::Optional<IncompleteRefTarget &>) == sizeof(void *));
static_assert(loia::is_trivially_copyable_v<loia::Optional<int &>>);
static_assert(loia::is_trivially_copyable_v<loia::Optional<Counter &>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<int &>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<NonRelocError &>>);

static_assert(loia::is_constructible_v<loia::Optional<int &>, int &>);
static_assert(loia::is_constructible_v<loia::Optional<const int &>, int &>);
static_assert(loia::is_constructible_v<loia::Optional<const int &>, const int &>);
static_assert(loia::is_constructible_v<loia::Optional<const int &>, loia::Optional<int &>>);
static_assert(loia::is_constructible_v<loia::Optional<BaseRef &>, DerivedRef &>);
static_assert(loia::is_constructible_v<loia::Optional<const BaseRef &>, loia::Optional<DerivedRef &>>);

static_assert(!loia::is_constructible_v<loia::Optional<int &>, const int &>);
static_assert(!loia::is_constructible_v<loia::Optional<int &>, loia::Optional<const int &>>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, int>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, int &&>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, const int &&>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, double &>);
static_assert(!loia::is_constructible_v<loia::Optional<const BaseRef &>, DerivedRef>);

// Expected<T &, E> triviality, relocatability, and anti-dangling constraints.
static_assert(loia::is_trivially_copyable_v<loia::Expected<int &, int>>);
static_assert(loia::is_trivially_copyable_v<loia::Expected<Counter &, int>>);
static_assert(loia::TriviallyRelocatable<loia::Expected<Counter &, int>>);
static_assert(!loia::TriviallyRelocatable<loia::Expected<int &, NonRelocError>>);

static_assert(loia::is_constructible_v<loia::Expected<int &, int>, int &>);
static_assert(loia::is_constructible_v<loia::Expected<const int &, int>, int &>);
static_assert(loia::is_constructible_v<loia::Expected<const int &, int>, const int &>);
static_assert(loia::is_constructible_v<loia::Expected<const int &, int>, loia::Expected<int &, int>>);
static_assert(loia::is_constructible_v<loia::Expected<BaseRef &, int>, DerivedRef &>);

static_assert(!loia::is_constructible_v<loia::Expected<int &, int>, const int &>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, int>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, int &&>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, const int &&>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, double &>);
static_assert(!loia::is_constructible_v<loia::Expected<const BaseRef &, int>, DerivedRef>);

struct NothrowImmovable {
    int a;
    int b;

    constexpr NothrowImmovable(int x, int y) noexcept : a(x), b(y) {}

    NothrowImmovable(const NothrowImmovable &) = delete;
    NothrowImmovable(NothrowImmovable &&) = delete;
    NothrowImmovable &operator=(const NothrowImmovable &) = delete;
    NothrowImmovable &operator=(NothrowImmovable &&) = delete;
};

struct NoEq {
    int v = 0;
};

struct ThrowingRefProxy {
    int *target = nullptr;
    bool should_throw = false;

    operator int &() {
        if (should_throw) throw 77;
        return *target;
    }
};

struct ThrowingCopyAndMoveTracked {
    static inline int alive = 0;
    static inline int throws_on_copy = 0;
    static inline int throws_on_move = 0;
    static inline int throws_on_value = 0;

    int value;

    explicit ThrowingCopyAndMoveTracked(int v) : value(v) {
        if (throws_on_value) throw 10;
        ++alive;
    }

    ThrowingCopyAndMoveTracked(const ThrowingCopyAndMoveTracked &o) : value(o.value) {
        if (throws_on_copy) throw 11;
        ++alive;
    }

    ThrowingCopyAndMoveTracked(ThrowingCopyAndMoveTracked &&o) : value(o.value) {
        if (throws_on_move) throw 12;
        ++alive;
    }

    ThrowingCopyAndMoveTracked &operator=(const ThrowingCopyAndMoveTracked &o) {
        if (throws_on_copy) throw 13;
        value = o.value;
        return *this;
    }

    ThrowingCopyAndMoveTracked &operator=(ThrowingCopyAndMoveTracked &&o) {
        if (throws_on_move) throw 14;
        value = o.value;
        return *this;
    }

    ~ThrowingCopyAndMoveTracked() { --alive; }

    static void reset() {
        alive = 0;
        throws_on_copy = 0;
        throws_on_move = 0;
        throws_on_value = 0;
    }
};

// P2988 value_type alignment on Optional<T &> and Expected<T &, E>.
static_assert(loia::SameAs<loia::Optional<int &>::value_type, int>);
static_assert(loia::SameAs<loia::Optional<const int &>::value_type, int>);
static_assert(loia::SameAs<loia::Expected<int &, int>::value_type, int>);
static_assert(loia::SameAs<loia::Expected<const int &, int>::value_type, int>);

// Throwing-conversion proxy propagates noexcept-ness accurately on Optional<T &> and Expected<T &, E>.
static_assert(loia::is_nothrow_constructible_v<loia::Optional<int &>, int &>);
static_assert(!loia::is_nothrow_constructible_v<loia::Optional<int &>, ThrowingRefProxy &>);
static_assert(loia::is_nothrow_constructible_v<loia::Expected<int &, Counter>, int &>);
static_assert(!loia::is_nothrow_constructible_v<loia::Expected<int &, Counter>, ThrowingRefProxy &>);

// Constrained equality on Expected, Ok, and Unexpected rejects non-equality-comparable types via SFINAE.
template <class T>
concept CanEqSelf = requires(const T &a, const T &b) { a == b; };

static_assert(CanEqSelf<loia::Expected<int, int>>);
static_assert(CanEqSelf<loia::Expected<int &, int>>);
static_assert(CanEqSelf<loia::Expected<void, int>>);
static_assert(CanEqSelf<loia::Unexpected<int>>);
static_assert(CanEqSelf<loia::Ok<int>>);
static_assert(!CanEqSelf<loia::Expected<NoEq, int>>);
static_assert(!CanEqSelf<loia::Expected<int, NoEq>>);
static_assert(!CanEqSelf<loia::Expected<void, NoEq>>);
static_assert(!CanEqSelf<loia::Expected<NoEq &, int>>);
static_assert(!CanEqSelf<loia::Unexpected<NoEq>>);
static_assert(!CanEqSelf<loia::Ok<NoEq>>);

// Expected::emplace / assignment / swap preserve never-valueless soundness.
template <class Exp, class... Args>
concept CanEmplace = requires(Exp &e, Args &&...args) { e.emplace(loia::forward<Args>(args)...); };

template <class Exp>
concept CanSwap = requires(Exp &a, Exp &b) { a.swap(b); };

static_assert(CanEmplace<loia::Expected<ThrowingCopyNothrowMove, int>, int>);
static_assert(CanEmplace<loia::Expected<loia::String, int>, const char *>);
static_assert(CanEmplace<loia::Expected<Counter, int>, int>);
static_assert(!CanEmplace<loia::Expected<ThrowingCopyAndMove, int>, int>);
static_assert(!CanEmplace<loia::Expected<Immovable, int>, int, int>);
static_assert(CanEmplace<loia::Expected<NothrowImmovable, int>, int, int>);
static_assert(CanEmplace<loia::Expected<int &, int>, int &>);
static_assert(!CanEmplace<loia::Expected<const int &, int>, int>);
static_assert(!CanEmplace<loia::Expected<const int &, int>, double &>);

static_assert(loia::is_copy_assignable_v<loia::Expected<ThrowingCopyAndMove, int>>);
static_assert(loia::is_move_assignable_v<loia::Expected<ThrowingCopyAndMove, int>>);
static_assert(CanSwap<loia::Expected<ThrowingCopyAndMove, int>>);
static_assert(!loia::is_copy_assignable_v<loia::Expected<ThrowingCopyAndMove, ThrowingCopyAndMove>>);
static_assert(!loia::is_move_assignable_v<loia::Expected<ThrowingCopyAndMove, ThrowingCopyAndMove>>);
static_assert(!CanSwap<loia::Expected<ThrowingCopyAndMove, ThrowingCopyAndMove>>);
static_assert(loia::is_copy_assignable_v<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);
static_assert(loia::is_move_assignable_v<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);

// Triviality & special member preservation static_asserts.
static_assert(loia::is_trivially_copyable_v<loia::Optional<int>>);
static_assert(loia::is_trivially_destructible_v<loia::Optional<int>>);
static_assert(loia::is_trivially_copy_constructible_v<loia::Optional<int>>);
static_assert(loia::is_trivially_move_constructible_v<loia::Optional<int>>);
static_assert(loia::is_trivially_copy_assignable_v<loia::Optional<int>>);
static_assert(loia::is_trivially_move_assignable_v<loia::Optional<int>>);

static_assert(!loia::is_trivially_copyable_v<loia::Optional<Counter>>);
static_assert(!loia::is_copy_constructible_v<loia::Optional<MoveOnlyTracked>>);
static_assert(!loia::is_copy_assignable_v<loia::Optional<MoveOnlyTracked>>);
static_assert(loia::is_move_constructible_v<loia::Optional<MoveOnlyTracked>>);
static_assert(loia::is_move_assignable_v<loia::Optional<MoveOnlyTracked>>);
static_assert(!loia::is_copy_constructible_v<loia::Optional<Immovable>>);
static_assert(!loia::is_move_constructible_v<loia::Optional<Immovable>>);

static_assert(loia::is_trivially_copyable_v<loia::Expected<int, int>>);
static_assert(loia::is_trivially_destructible_v<loia::Expected<int, int>>);
static_assert(loia::is_trivially_copyable_v<loia::Expected<void, int>>);
static_assert(loia::is_trivially_destructible_v<loia::Expected<void, int>>);
static_assert(!loia::is_trivially_copyable_v<loia::Expected<Counter, int>>);
static_assert(!loia::is_trivially_copyable_v<loia::Expected<int, Counter>>);
static_assert(!loia::is_copy_constructible_v<loia::Expected<MoveOnlyTracked, int>>);
static_assert(loia::is_move_constructible_v<loia::Expected<MoveOnlyTracked, int>>);
static_assert(!loia::is_copy_constructible_v<loia::Expected<void, MoveOnlyTracked>>);
static_assert(loia::is_move_constructible_v<loia::Expected<void, MoveOnlyTracked>>);

consteval int consteval_optional_mutations() {
    // int: emplace, operator=, swap, reset, opt = {}.
    loia::Optional<int> oi;
    oi.emplace(10);
    oi = 20;
    loia::Optional<int> oi2;
    oi.swap(oi2);
    if (oi.has_value() || !oi2.has_value() || *oi2 != 20) return -1;
    oi2 = {};
    if (oi2.has_value()) return -2;

    // NonTrivialDefault: emplace, operator=, swap, reset, opt = {}.
    loia::Optional<NonTrivialDefault> on;
    on.emplace(7);
    if (!on || on->x != 7) return -3;
    on = NonTrivialDefault(11);
    loia::Optional<NonTrivialDefault> on2;
    on.swap(on2);
    if (on.has_value() || !on2 || on2->x != 11) return -4;
    on.emplace(19);
    on.swap(on2);
    if (on->x != 11 || on2->x != 19) return -5;
    on = {};
    if (on.has_value()) return -6;

    // NoDefault: emplace & swap from empty.
    loia::Optional<NoDefault> nd;
    nd.emplace(5);
    loia::Optional<NoDefault> nd2;
    nd.swap(nd2);
    if (nd.has_value() || !nd2 || nd2->x != 5) return -7;

    return on2->x + nd2->x;
}

static_assert(consteval_optional_mutations() == 24);

consteval int consteval_expected_mutations() {
    loia::Expected<int, int> ei(loia::unexpect, 3);
    ei.emplace(10);
    if (!ei || *ei != 10) return -1;
    ei = loia::Unexpected(4);
    if (ei || ei.error() != 4) return -2;
    ei = 15;
    if (!ei || *ei != 15) return -3;

    loia::Expected<NonTrivialDefault, NonTrivialDefault> en(loia::unexpect, 2);
    en.emplace(9);
    if (!en || en->x != 9) return -4;
    en = loia::Unexpected(NonTrivialDefault(6));
    if (en || en.error().x != 6) return -5;
    en = NonTrivialDefault(12);
    if (!en || en->x != 12) return -6;

    loia::Expected<void, NonTrivialDefault> ev;
    ev = loia::Unexpected(NonTrivialDefault(8));
    if (ev || ev.error().x != 8) return -7;
    ev.emplace();
    if (!ev) return -8;

    return *ei + en->x;
}

static_assert(consteval_expected_mutations() == 27);

// Constexpr evaluation checks.
constexpr int constexpr_optional_checks() {
    loia::Optional<int> a;
    loia::Optional<int> b = 21;
    const loia::Optional<int> cb = 3;
    auto c = b.transform([](int x) { return x * 2; }).and_then([](int x) { return loia::Optional<int>(x + 5); }).or_else([] {
        return loia::Optional<int>(0);
    });
    auto d = a.or_else([] { return loia::Optional<int>(7); });
    const int deref_sum = *b + *cb + *loia::Optional<int>(4) + *static_cast<const loia::Optional<int> &&>(cb);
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
    loia::Expected<int, int> ok(10);
    const loia::Expected<int, int> cok(2);
    loia::Expected<int, int> err(loia::Unexpected(3));
    auto r1 = ok.transform([](int x) { return x + 4; }).and_then([](int x) { return loia::Expected<int, int>(x * 2); });
    auto r2 = err.or_else([](int e) { return loia::Expected<int, int>(e * 10); });
    loia::Expected<void, int> vok;
    *vok;
    auto r3 = vok.transform([] { return 5; });
    const int deref_sum = *ok + *cok + *loia::Expected<int, int>(4) + *static_cast<const loia::Expected<int, int> &&>(cok);
    if (deref_sum != 18) return -1;
    if (ok.ok() != 10 || ok.err().has_value()) return -2;
    if (err.ok().has_value() || err.err() != 3) return -3;
    if (err.value_or_else([](int e) { return e * 4; }) != 12) return -4;
    if (err.value_or_else([] { return 99; }) != 99) return -5;
    if (ok.value_or_else([](int) { return -1; }) != 10) return -6;
    if (vok.err().has_value()) return -7;
    loia::Expected<void, int> verr(loia::unexpect, 7);
    if (verr.err() != 7) return -8;

    loia::Expected<int, int> sw_a(10);
    loia::Expected<int, int> sw_b(loia::unexpect, 20);
    loia::swap(sw_a, sw_b);
    if (sw_a.has_value() || sw_a.error() != 20 || !sw_b.has_value() || *sw_b != 10) return -9;
    loia::swap(vok, verr);
    if (vok.has_value() || vok.error() != 7 || !verr.has_value()) return -10;
    return r1.value() + r2.value() + r3.value();
}

static_assert(constexpr_expected_checks() == 63);

consteval int consteval_optional_ref_checks() {
    int a = 10;
    int b = 25;
    loia::Optional<int &> empty;
    if (empty.has_value() || empty != loia::nullopt) return -1;
    if (empty.value_or(7) != 7) return -2;
    if (empty.value_or_else([] { return 9; }) != 9) return -3;

    loia::Optional<int &> ref = a;
    if (!ref || !ref.has_value() || ref == loia::nullopt) return -4;
    *ref = 12;
    if (a != 12) return -5;

    // emplace rebinds the reference without mutating a.
    ref.emplace(b);
    *ref = 30;
    if (a != 12 || b != 30) return -6;

    loia::Optional<const int &> cref = ref;
    if (!cref || *cref != 30 || cref != ref || cref != 30) return -7;

    auto doubled = cref.transform([](const int &x) { return x * 2; });
    if (!doubled || *doubled != 60) return -8;

    // transform returning lvalue reference yields Optional<U &>.
    struct PairBox {
        int left;
        int right;
    };

    PairBox pb{3, 4};
    loia::Optional<PairBox &> opb = pb;
    loia::Optional<int &> oleft = opb.transform(&PairBox::left);
    if (!oleft || *oleft != 3) return -9;
    *oleft = 8;
    if (pb.left != 8) return -10;

    auto taken = ref.take();
    if (ref.has_value() || !taken || *taken != 30) return -11;
    auto recovered = ref.or_else([&] { return loia::Optional<int &>(a); });
    if (!recovered || &(*recovered) != &a) return -12;

    bool flag = false;
    loia::Optional<bool &> ob = flag;
    if (!ob.has_value() || *ob != false) return -13;
    *ob = true;
    if (!flag) return -14;

    return a + b + pb.left;
}

static_assert(consteval_optional_ref_checks() == 50);

consteval int consteval_expected_ref_and_helpers_checks() {
    int x = 10;
    int y = 20;

    loia::Expected<int &, int> r_ok = x;
    loia::Expected<int &, int> r_err = loia::err(404);
    if (!r_ok.is_ok() || r_ok.is_err() || !r_ok.has_value() || !r_ok) return -1;
    if (r_err.is_ok() || !r_err.is_err() || r_err.has_value() || r_err) return -2;

    *r_ok = 15;
    if (x != 15) return -3;
    if (r_ok.ok() != 15 || r_ok.err().has_value()) return -4;
    if (r_err.ok().has_value() || r_err.err() != 404) return -5;
    if (r_err.value_or(99) != 99) return -6;
    if (r_err.value_or_else([](int e) { return e - 400; }) != 4) return -7;
    if (r_err.value_or_else([] { return 88; }) != 88) return -8;

    r_err.emplace(y);
    if (!r_err.is_ok() || &(*r_err) != &y) return -9;

    loia::Expected<const int &, int> cr = r_ok;
    if (!cr.is_ok() || *cr != 15) return -10;

    auto t_val = cr.transform([](const int &v) { return v + 5; });
    if (!t_val.is_ok() || *t_val != 20) return -11;

    loia::Expected<int, int> val_exp = loia::ok(7);
    if (!val_exp.is_ok() || val_exp.is_err() || val_exp != loia::ok(7)) return -12;
    val_exp = loia::err(13);
    if (!val_exp.is_err() || val_exp != loia::err(13)) return -13;

    loia::Expected<void, int> void_exp = loia::ok();
    if (!void_exp.is_ok() || void_exp.is_err() || void_exp != loia::ok()) return -14;
    void_exp = loia::err(9);
    if (!void_exp.is_err() || void_exp != loia::err(9)) return -15;
    void_exp = loia::ok();
    if (!void_exp.is_ok()) return -16;

    return *r_ok + *r_err + *t_val;
}

static_assert(consteval_expected_ref_and_helpers_checks() == 55);

TEST(OptionalTest, LifetimeCountingAndTransitions) {
    Counter::reset();
    {
        loia::Optional<Counter> a;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a, loia::nullopt);
        EXPECT_EQ(Counter::alive, 0);

        a.emplace(10);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(Counter::alive, 1);

        // Copy engaged -> engaged and empty -> engaged.
        loia::Optional<Counter> b = a;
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
        loia::Optional<Counter> moved = loia::move(b);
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
        loia::Optional<Counter> empty;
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
        loia::Optional<MoveOnlyTracked> m(loia::in_place, 42);
        EXPECT_EQ(MoveOnlyTracked::alive, 1);
        loia::Optional<MoveOnlyTracked> m2 = loia::move(m);
        EXPECT_TRUE(m2.has_value());
        EXPECT_EQ(m2->id, 42);
        EXPECT_EQ(MoveOnlyTracked::alive, 2);

        auto res = loia::move(m2).and_then([](MoveOnlyTracked &&x) { return loia::Optional<int>(x.id * 2); }).transform([](int v) {
            return v + 1;
        });
        EXPECT_EQ(res, 85);

        loia::Optional<Immovable> imm(loia::in_place, 3, 4);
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
        loia::Expected<Counter, Counter> a(loia::in_place, 10);
        loia::Expected<Counter, Counter> e(loia::unexpect, 99);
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
        a = loia::Unexpected(Counter(77));
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 77);
        EXPECT_EQ(Counter::alive, 2);

        EXPECT_EQ(a.value_or(Counter(5)).value, 5);
        EXPECT_EQ(a.error_or(Counter(0)).value, 77);
        EXPECT_FALSE(a.ok().has_value());
        EXPECT_EQ(a.err()->value, 77);

        // Expected::emplace with non-nothrow loia::String and swap across value/error.
        loia::Expected<loia::String, int> sexp(loia::unexpect, 404);
        sexp.emplace("hello-long-heap-string-exceeding-23-bytes");
        EXPECT_TRUE(sexp.has_value());
        EXPECT_EQ(*sexp, "hello-long-heap-string-exceeding-23-bytes");
        loia::Expected<loia::String, int> sexp2(loia::unexpect, 500);
        loia::swap(sexp, sexp2);
        EXPECT_FALSE(sexp.has_value());
        EXPECT_EQ(sexp.error(), 500);
        EXPECT_TRUE(sexp2.has_value());
        EXPECT_EQ(*sexp2, "hello-long-heap-string-exceeding-23-bytes");
        EXPECT_EQ(loia::move(sexp2).ok(), loia::String("hello-long-heap-string-exceeding-23-bytes"));
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(ExpectedTest, VoidSpecializationAndMonadic) {
    Counter::reset();
    {
        loia::Expected<void, Counter> ok;
        EXPECT_TRUE(ok.has_value());
        ok.value();
        *ok;
        EXPECT_EQ(Counter::alive, 0);

        loia::Expected<void, Counter> fail(loia::unexpect, 404);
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
        auto vchain = ok.and_then([&]() -> loia::Expected<void, Counter> {
            side_effect = 1;
            return {};
        });
        EXPECT_TRUE(vchain.has_value());
        EXPECT_EQ(side_effect, 1);

        auto recovered = fail.or_else([](const Counter &) -> loia::Expected<void, int> { return {}; });
        EXPECT_TRUE(recovered.has_value());

        fail.emplace();
        EXPECT_TRUE(fail.has_value());
        EXPECT_EQ(Counter::alive, 1); // t2 still holds Counter(404)
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(OptionalTest, EmptyBraceAssignmentResetsScalarsAndClasses) {
    loia::Optional<int> oi = 5;
    EXPECT_TRUE(oi.has_value());
    oi = {};
    EXPECT_FALSE(oi.has_value());
    oi = 42;
    EXPECT_TRUE(oi.has_value());
    EXPECT_EQ(*oi, 42);

    loia::Optional<double> od = 3.5;
    od = {};
    EXPECT_FALSE(od.has_value());

    int x = 1;
    loia::Optional<int *> op = &x;
    op = {};
    EXPECT_FALSE(op.has_value());

    struct NonScalarAgg {
        int a = 9;
    };

    loia::Optional<NonScalarAgg> oa = NonScalarAgg{3};
    oa = {};
    EXPECT_FALSE(oa.has_value());

    loia::Optional<NonTrivialDefault> oc = NonTrivialDefault(7);
    oc = {};
    EXPECT_FALSE(oc.has_value());
}

TEST(ExpectedTest, ExceptionSafeCrossAlternativeAssignmentNoDoubleDestroy) {
    ThrowingCopyNothrowMove::reset();
    {
        loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove> a(loia::in_place, 10);
        loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove> e(loia::unexpect, 99);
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
        loia::Unexpected<ThrowingCopyNothrowMove> uerr(loia::in_place, 77);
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

TEST(OptionalTest, OptionalBoolAndOptionalRefRuntime) {
    loia::Optional<bool> ob_empty;
    loia::Optional<bool> ob_false = false;
    loia::Optional<bool> ob_true = true;
    EXPECT_FALSE(ob_empty.has_value());
    EXPECT_TRUE(ob_false.has_value());
    EXPECT_FALSE(*ob_false);
    EXPECT_TRUE(ob_true.has_value());
    EXPECT_TRUE(*ob_true);
    EXPECT_TRUE(ob_empty.value_or_else([] { return true; }));
    EXPECT_FALSE(ob_false.value_or_else([] { return true; }));

    int lazy_calls = 0;
    loia::Optional<int> engaged = 42;
    EXPECT_EQ(engaged.value_or_else([&] {
        ++lazy_calls;
        return 99;
    }),
              42);
    EXPECT_EQ(lazy_calls, 0);
    loia::Optional<int> empty_i;
    EXPECT_EQ(empty_i.value_or_else([&] {
        ++lazy_calls;
        return 99;
    }),
              99);
    EXPECT_EQ(lazy_calls, 1);

    DerivedRef d{};
    d.base_val = 11;
    d.derived_val = 22;
    loia::Optional<DerivedRef &> od = d;
    loia::Optional<BaseRef &> obase = od;
    loia::Optional<const BaseRef &> ocbase = obase;
    ASSERT_TRUE(ocbase.has_value());
    EXPECT_EQ(ocbase->base_val, 11);
    obase->base_val = 33;
    EXPECT_EQ(d.base_val, 33);
    EXPECT_EQ(ocbase->base_val, 33);

    int x = 1;
    int y = 2;
    loia::Optional<int &> ox = x;
    loia::Optional<int &> oy = y;
    loia::swap(ox, oy);
    EXPECT_EQ(&(*ox), &y);
    EXPECT_EQ(&(*oy), &x);

    auto chained = ox.and_then([](int &v) -> loia::Optional<int &> {
        v += 10;
        return v;
    });
    ASSERT_TRUE(chained.has_value());
    EXPECT_EQ(y, 12);
    EXPECT_EQ(&(*chained), &y);
}

TEST(ExpectedTest, ExpectedRefHelpersAndRelaxedEmplace) {
    Counter::reset();
    {
        int x = 5;
        int y = 9;
        loia::Expected<int &, Counter> r_ok = x;
        loia::Expected<int &, Counter> r_err = loia::err(Counter(404));
        EXPECT_TRUE(r_ok.is_ok());
        EXPECT_FALSE(r_ok.is_err());
        EXPECT_FALSE(r_err.is_ok());
        EXPECT_TRUE(r_err.is_err());
        EXPECT_EQ(Counter::alive, 1);

        // Assign err -> ref destroys Counter error.
        r_err = r_ok;
        EXPECT_TRUE(r_err.is_ok());
        EXPECT_EQ(&(*r_err), &x);
        EXPECT_EQ(Counter::alive, 0);

        // Assign ref -> err constructs Counter error.
        r_err = loia::err(Counter(500));
        EXPECT_TRUE(r_err.is_err());
        EXPECT_EQ(r_err.error().value, 500);
        EXPECT_EQ(Counter::alive, 1);

        // Swap ref and err.
        r_ok.emplace(y);
        loia::swap(r_ok, r_err);
        EXPECT_TRUE(r_ok.is_err());
        EXPECT_EQ(r_ok.error().value, 500);
        EXPECT_TRUE(r_err.is_ok());
        EXPECT_EQ(&(*r_err), &y);

        // Monadic on Expected<T &, E>.
        auto recovered = r_ok.or_else([&](const Counter &c) -> loia::Expected<int &, int> {
            EXPECT_EQ(c.value, 500);
            return x;
        });
        ASSERT_TRUE(recovered.is_ok());
        EXPECT_EQ(&(*recovered), &x);

        auto mapped_err = r_ok.transform_error([](const Counter &c) { return c.value + 1; });
        EXPECT_TRUE(mapped_err.is_err());
        EXPECT_EQ(mapped_err.error(), 501);

        auto t_void = r_err.transform([](int &v) { v += 100; });
        EXPECT_TRUE(t_void.is_ok());
        EXPECT_EQ(y, 109);
    }
    EXPECT_EQ(Counter::alive, 0);

    // Cross-alternative assignment & swap work when at least one side is nothrow-movable (with rollback on throw).
    ThrowingCopyAndMoveTracked::reset();
    ThrowingCopyNothrowMove::reset();
    {
        loia::Expected<ThrowingCopyAndMoveTracked, ThrowingCopyNothrowMove> e_err(loia::unexpect, 404);
        loia::Expected<ThrowingCopyAndMoveTracked, ThrowingCopyNothrowMove> e_val(loia::in_place, 42);
        EXPECT_EQ(ThrowingCopyAndMoveTracked::alive, 1);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 1);

        // E -> T copy assignment throws during T copy ctor: E must be restored via rollback, no double-destroy.
        ThrowingCopyAndMoveTracked::throws_on_copy = 1;
        EXPECT_THROW(e_err = e_val, int);
        EXPECT_TRUE(e_err.is_err());
        EXPECT_EQ(e_err.error().value, 404);
        EXPECT_EQ(ThrowingCopyAndMoveTracked::alive, 1);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 1);
        ThrowingCopyAndMoveTracked::throws_on_copy = 0;

        // Swap throws during T move ctor: both sides stay valid, no double-destroy.
        ThrowingCopyAndMoveTracked::throws_on_move = 1;
        EXPECT_THROW(loia::swap(e_val, e_err), int);
        EXPECT_TRUE(e_val.is_ok());
        EXPECT_EQ(e_val->value, 42);
        EXPECT_TRUE(e_err.is_err());
        EXPECT_EQ(e_err.error().value, 404);
        EXPECT_EQ(ThrowingCopyAndMoveTracked::alive, 1);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 1);
        ThrowingCopyAndMoveTracked::throws_on_move = 0;

        // Successful swap & assignment after failed attempts.
        loia::swap(e_val, e_err);
        EXPECT_TRUE(e_val.is_err());
        EXPECT_EQ(e_val.error().value, 404);
        EXPECT_TRUE(e_err.is_ok());
        EXPECT_EQ(e_err->value, 42);
    }
    EXPECT_EQ(ThrowingCopyAndMoveTracked::alive, 0);
    EXPECT_EQ(ThrowingCopyNothrowMove::alive, 0);

    // Nothrow-constructible immovable types can emplace directly in-place.
    loia::Expected<NothrowImmovable, int> imm = loia::err(7);
    imm.emplace(10, 20);
    EXPECT_TRUE(imm.is_ok());
    EXPECT_EQ(imm->a, 10);
    EXPECT_EQ(imm->b, 20);

    // Throwing conversion proxy on Optional<T &> and Expected<T &, E> preserves state and does not terminate.
    Counter::reset();
    {
        int x = 10;
        int y = 20;
        ThrowingRefProxy bad_proxy{&y, true};
        ThrowingRefProxy good_proxy{&y, false};

        EXPECT_THROW((void) loia::Optional<int &>(bad_proxy), int);
        loia::Optional<int &> oref = x;
        EXPECT_THROW((void) oref.emplace(bad_proxy), int);
        EXPECT_TRUE(oref.has_value());
        EXPECT_EQ(&(*oref), &x);
        oref.emplace(good_proxy);
        EXPECT_EQ(&(*oref), &y);

        EXPECT_THROW((void) (loia::Expected<int &, Counter>(bad_proxy)), int);
        loia::Expected<int &, Counter> eref(loia::unexpect, 503);
        EXPECT_EQ(Counter::alive, 1);
        EXPECT_THROW((void) eref.emplace(bad_proxy), int);
        EXPECT_TRUE(eref.is_err());
        EXPECT_EQ(eref.error().value, 503);
        EXPECT_EQ(Counter::alive, 1);
        eref.emplace(good_proxy);
        EXPECT_TRUE(eref.is_ok());
        EXPECT_EQ(&(*eref), &y);
        EXPECT_EQ(Counter::alive, 0);
    }
    EXPECT_EQ(Counter::alive, 0);

    // Move-only loia::ok helper.
    MoveOnlyTracked::alive = 0;
    {
        auto make_res = [](bool succeed) -> loia::Expected<MoveOnlyTracked, int> {
            if (succeed) return loia::ok(MoveOnlyTracked(77));
            return loia::err(99);
        };
        auto r1 = make_res(true);
        ASSERT_TRUE(r1.is_ok());
        EXPECT_EQ(r1->id, 77);
        auto r2 = make_res(false);
        ASSERT_TRUE(r2.is_err());
        EXPECT_EQ(r2.error(), 99);
    }
    EXPECT_EQ(MoveOnlyTracked::alive, 0);
}

} // namespace
