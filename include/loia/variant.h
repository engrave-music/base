#pragma once

#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

struct Monostate {
    friend constexpr bool operator==(Monostate, Monostate) noexcept { return true; }

    friend constexpr bool operator!=(Monostate, Monostate) noexcept { return false; }

    friend constexpr bool operator<(Monostate, Monostate) noexcept { return false; }

    friend constexpr bool operator<=(Monostate, Monostate) noexcept { return true; }

    friend constexpr bool operator>(Monostate, Monostate) noexcept { return false; }

    friend constexpr bool operator>=(Monostate, Monostate) noexcept { return true; }
};

template <class T>
struct InPlaceTypeT {
    explicit constexpr InPlaceTypeT() = default;
};

template <class T>
using in_place_type_t = InPlaceTypeT<T>;

template <class T>
inline constexpr InPlaceTypeT<T> in_place_type{};

template <usize I>
struct InPlaceIndexT {
    explicit constexpr InPlaceIndexT() = default;
};

template <usize I>
using in_place_index_t = InPlaceIndexT<I>;

template <usize I>
inline constexpr InPlaceIndexT<I> in_place_index{};

inline constexpr usize kVariantNpos = ~usize{0};

template <class... Ts>
class Variant;

template <class T>
struct VariantSize;

template <class... Ts>
struct VariantSize<Variant<Ts...>> : integral_constant<usize, sizeof...(Ts)> {};

template <class T>
struct VariantSize<const T> : VariantSize<T> {};

template <class T>
struct VariantSize<volatile T> : VariantSize<T> {};

template <class T>
struct VariantSize<const volatile T> : VariantSize<T> {};

template <class T>
inline constexpr usize variant_size_v = VariantSize<T>::value;

template <usize I, class T>
struct VariantAlternative;

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
struct VariantAlternative<I, Variant<Ts...>> {
    using type = __type_pack_element<I, Ts...>;
};

template <usize I, class T>
struct VariantAlternative<I, const T> {
    using type = const typename VariantAlternative<I, T>::type;
};

template <usize I, class T>
struct VariantAlternative<I, volatile T> {
    using type = volatile typename VariantAlternative<I, T>::type;
};

template <usize I, class T>
struct VariantAlternative<I, const volatile T> {
    using type = const volatile typename VariantAlternative<I, T>::type;
};

template <usize I, class T>
using variant_alternative_t = typename VariantAlternative<I, T>::type;

template <class... Fs>
struct
#if defined(_MSC_VER)
    __declspec(empty_bases)
#endif
    Overloaded : Fs... {
    using Fs::operator()...;
};

template <class... Fs>
Overloaded(Fs...) -> Overloaded<Fs...>;

namespace detail {

template <class T>
inline constexpr bool is_variant_v = false;

template <class... Ts>
inline constexpr bool is_variant_v<Variant<Ts...>> = true;

template <class T>
inline constexpr bool is_in_place_type_v = false;

template <class T>
inline constexpr bool is_in_place_type_v<InPlaceTypeT<T>> = true;

template <class T>
inline constexpr bool is_in_place_index_v = false;

template <usize I>
inline constexpr bool is_in_place_index_v<InPlaceIndexT<I>> = true;

template <class T, class... Ts>
inline constexpr usize variant_type_count_v = (usize{0} + ... + (is_same_v<T, Ts> ? usize{1} : usize{0}));

template <class T, class... Ts>
consteval usize variant_find_type_index() {
    constexpr bool matches[] = {is_same_v<T, Ts>..., false};
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        if (matches[i]) return i;
    }
    return kVariantNpos;
}

template <class T>
struct VariantNarrowingArr {
    T elem[1];
};

template <class Ti, class T>
concept VariantValidConversion = (!is_same_v<remove_cv_t<Ti>, bool> || is_same_v<remove_cvref_t<T>, bool>) &&
                                 requires(T &&t) { VariantNarrowingArr<Ti>{{loia::forward<T>(t)}}; };

template <usize I, class Ti, class T>
struct VariantOverloadLeaf {
    static void select();
};

template <usize I, class Ti, class T>
    requires VariantValidConversion<Ti, T>
struct VariantOverloadLeaf<I, Ti, T> {
    static integral_constant<usize, I> select(Ti);
};

template <class Seq, class T, class... Ts>
struct VariantOverloadSet;

template <usize... Is, class T, class... Ts>
struct VariantOverloadSet<IndexSeq<Is...>, T, Ts...> : VariantOverloadLeaf<Is, Ts, T>... {
    using VariantOverloadLeaf<Is, Ts, T>::select...;
};

template <class T, class... Ts>
concept VariantHasBestAlt = requires(T &&t) { VariantOverloadSet<MakeIndexSeq<sizeof...(Ts)>, T, Ts...>::select(loia::forward<T>(t)); };

template <class T, class... Ts>
inline constexpr usize variant_best_alt_v =
    decltype(VariantOverloadSet<MakeIndexSeq<sizeof...(Ts)>, T, Ts...>::select(loia::declval<T>()))::value;

// Direct chunked 32-way switch dispatch with zero function-pointer tables.
// Supports arbitrary alternative counts via O(log(N/32)) binary range splitting.
template <class R, usize Base, usize End, class Fn>
constexpr R visit_index_32(usize idx, Fn &&fn) {
    auto call = [&]<usize Offset>() -> R {
        if constexpr (Base + Offset < End) {
            if constexpr (is_void_v<R>) {
                fn.template operator()<Base + Offset>();
                return;
            } else {
                return fn.template operator()<Base + Offset>();
            }
        } else {
            loia::unreachable();
        }
    };
    switch (idx - Base) {
        case 0: return call.template operator()<0>();
        case 1: return call.template operator()<1>();
        case 2: return call.template operator()<2>();
        case 3: return call.template operator()<3>();
        case 4: return call.template operator()<4>();
        case 5: return call.template operator()<5>();
        case 6: return call.template operator()<6>();
        case 7: return call.template operator()<7>();
        case 8: return call.template operator()<8>();
        case 9: return call.template operator()<9>();
        case 10: return call.template operator()<10>();
        case 11: return call.template operator()<11>();
        case 12: return call.template operator()<12>();
        case 13: return call.template operator()<13>();
        case 14: return call.template operator()<14>();
        case 15: return call.template operator()<15>();
        case 16: return call.template operator()<16>();
        case 17: return call.template operator()<17>();
        case 18: return call.template operator()<18>();
        case 19: return call.template operator()<19>();
        case 20: return call.template operator()<20>();
        case 21: return call.template operator()<21>();
        case 22: return call.template operator()<22>();
        case 23: return call.template operator()<23>();
        case 24: return call.template operator()<24>();
        case 25: return call.template operator()<25>();
        case 26: return call.template operator()<26>();
        case 27: return call.template operator()<27>();
        case 28: return call.template operator()<28>();
        case 29: return call.template operator()<29>();
        case 30: return call.template operator()<30>();
        case 31: return call.template operator()<31>();
        default: loia::unreachable();
    }
}

template <class R, usize Base, usize End, class Fn>
constexpr R visit_index_range(usize idx, Fn &&fn) {
    if constexpr (End - Base <= 32) {
        return visit_index_32<R, Base, End>(idx, loia::forward<Fn>(fn));
    } else {
        constexpr usize kMid = Base + ((End - Base) / 2);
        if (idx < kMid) {
            return visit_index_range<R, Base, kMid>(idx, loia::forward<Fn>(fn));
        }
        return visit_index_range<R, kMid, End>(idx, loia::forward<Fn>(fn));
    }
}

template <class R, usize N, class Fn>
constexpr R visit_index(usize idx, Fn &&fn) {
    return visit_index_range<R, 0, N>(idx, loia::forward<Fn>(fn));
}

template <bool TriviallyDestructible, class... Ts>
union VariantUnion;

template <class Head>
union VariantUnion<true, Head> {
    char empty_;
    Head head_;

    constexpr VariantUnion() noexcept : empty_(0) {}

    template <class... Args>
    constexpr explicit VariantUnion(InPlaceIndexT<0>, Args &&...args) noexcept(is_nothrow_constructible_v<Head, Args...>)
        : head_(loia::forward<Args>(args)...) {}

    constexpr VariantUnion(const VariantUnion &) = default;
    constexpr VariantUnion(VariantUnion &&) = default;
    constexpr VariantUnion &operator=(const VariantUnion &) = default;
    constexpr VariantUnion &operator=(VariantUnion &&) = default;
    constexpr ~VariantUnion() = default;

    template <usize I>
        requires(I == 0)
    [[nodiscard]] constexpr Head &get() & noexcept {
        return head_;
    }

    template <usize I>
        requires(I == 0)
    [[nodiscard]] constexpr const Head &get() const & noexcept {
        return head_;
    }

    template <usize I, class... Args>
        requires(I == 0 && is_constructible_v<Head, Args...>)
    constexpr Head &construct(Args &&...args) noexcept(is_nothrow_constructible_v<Head, Args...>) {
        return *loia::construct_at(loia::addressof(head_), loia::forward<Args>(args)...);
    }

    template <usize I>
        requires(I == 0)
    constexpr void destroy() noexcept {}
};

template <class Head>
union VariantUnion<false, Head> {
    char empty_;
    Head head_;

    constexpr VariantUnion() noexcept : empty_(0) {}

    template <class... Args>
    constexpr explicit VariantUnion(InPlaceIndexT<0>, Args &&...args) noexcept(is_nothrow_constructible_v<Head, Args...>)
        : head_(loia::forward<Args>(args)...) {}

    constexpr VariantUnion(const VariantUnion &) = default;
    constexpr VariantUnion(VariantUnion &&) = default;
    constexpr VariantUnion &operator=(const VariantUnion &) = default;
    constexpr VariantUnion &operator=(VariantUnion &&) = default;

    constexpr ~VariantUnion() {}

    template <usize I>
        requires(I == 0)
    [[nodiscard]] constexpr Head &get() & noexcept {
        return head_;
    }

    template <usize I>
        requires(I == 0)
    [[nodiscard]] constexpr const Head &get() const & noexcept {
        return head_;
    }

    template <usize I, class... Args>
        requires(I == 0 && is_constructible_v<Head, Args...>)
    constexpr Head &construct(Args &&...args) noexcept(is_nothrow_constructible_v<Head, Args...>) {
        return *loia::construct_at(loia::addressof(head_), loia::forward<Args>(args)...);
    }

    template <usize I>
        requires(I == 0)
    constexpr void destroy() noexcept {
        loia::destroy_at(loia::addressof(head_));
    }
};

template <class Head, class... Tail>
union VariantUnion<true, Head, Tail...> {
    char empty_;
    Head head_;
    VariantUnion<true, Tail...> tail_;

    constexpr VariantUnion() noexcept : empty_(0) {}

    template <class... Args>
    constexpr explicit VariantUnion(InPlaceIndexT<0>, Args &&...args) noexcept(is_nothrow_constructible_v<Head, Args...>)
        : head_(loia::forward<Args>(args)...) {}

    template <usize I, class... Args>
        requires(I > 0)
    constexpr explicit VariantUnion(InPlaceIndexT<I>, Args &&...args) noexcept(
        is_nothrow_constructible_v<VariantUnion<true, Tail...>, InPlaceIndexT<I - 1>, Args...>)
        : tail_(in_place_index<I - 1>, loia::forward<Args>(args)...) {}

    constexpr VariantUnion(const VariantUnion &) = default;
    constexpr VariantUnion(VariantUnion &&) = default;
    constexpr VariantUnion &operator=(const VariantUnion &) = default;
    constexpr VariantUnion &operator=(VariantUnion &&) = default;
    constexpr ~VariantUnion() = default;

    template <usize I>
    [[nodiscard]] constexpr auto &get() & noexcept {
        if constexpr (I == 0) {
            return head_;
        } else {
            return tail_.template get<I - 1>();
        }
    }

    template <usize I>
    [[nodiscard]] constexpr const auto &get() const & noexcept {
        if constexpr (I == 0) {
            return head_;
        } else {
            return tail_.template get<I - 1>();
        }
    }

    template <usize I, class... Args>
        requires(I <= sizeof...(Tail) && is_constructible_v<__type_pack_element<I, Head, Tail...>, Args...>)
    constexpr auto &construct(Args &&...args) noexcept(is_nothrow_constructible_v<__type_pack_element<I, Head, Tail...>, Args...>) {
        if constexpr (I == 0) {
            return *loia::construct_at(loia::addressof(head_), loia::forward<Args>(args)...);
        } else {
            return loia::construct_at(loia::addressof(tail_), in_place_index<I - 1>, loia::forward<Args>(args)...)->template get<I - 1>();
        }
    }

    template <usize I>
        requires(I <= sizeof...(Tail))
    constexpr void destroy() noexcept {}
};

template <class Head, class... Tail>
union VariantUnion<false, Head, Tail...> {
    char empty_;
    Head head_;
    VariantUnion<false, Tail...> tail_;

    constexpr VariantUnion() noexcept : empty_(0) {}

    template <class... Args>
    constexpr explicit VariantUnion(InPlaceIndexT<0>, Args &&...args) noexcept(is_nothrow_constructible_v<Head, Args...>)
        : head_(loia::forward<Args>(args)...) {}

    template <usize I, class... Args>
        requires(I > 0)
    constexpr explicit VariantUnion(InPlaceIndexT<I>, Args &&...args) noexcept(
        is_nothrow_constructible_v<VariantUnion<false, Tail...>, InPlaceIndexT<I - 1>, Args...>)
        : tail_(in_place_index<I - 1>, loia::forward<Args>(args)...) {}

    constexpr VariantUnion(const VariantUnion &) = default;
    constexpr VariantUnion(VariantUnion &&) = default;
    constexpr VariantUnion &operator=(const VariantUnion &) = default;
    constexpr VariantUnion &operator=(VariantUnion &&) = default;

    constexpr ~VariantUnion() {}

    template <usize I>
    [[nodiscard]] constexpr auto &get() & noexcept {
        if constexpr (I == 0) {
            return head_;
        } else {
            return tail_.template get<I - 1>();
        }
    }

    template <usize I>
    [[nodiscard]] constexpr const auto &get() const & noexcept {
        if constexpr (I == 0) {
            return head_;
        } else {
            return tail_.template get<I - 1>();
        }
    }

    template <usize I, class... Args>
        requires(I <= sizeof...(Tail) && is_constructible_v<__type_pack_element<I, Head, Tail...>, Args...>)
    constexpr auto &construct(Args &&...args) noexcept(is_nothrow_constructible_v<__type_pack_element<I, Head, Tail...>, Args...>) {
        if constexpr (I == 0) {
            return *loia::construct_at(loia::addressof(head_), loia::forward<Args>(args)...);
        } else {
            return loia::construct_at(loia::addressof(tail_), in_place_index<I - 1>, loia::forward<Args>(args)...)->template get<I - 1>();
        }
    }

    template <usize I>
        requires(I <= sizeof...(Tail))
    constexpr void destroy() noexcept {
        if constexpr (I == 0) {
            loia::destroy_at(loia::addressof(head_));
        } else {
            tail_.template destroy<I - 1>();
            loia::destroy_at(loia::addressof(tail_));
        }
    }
};

struct VariantAccess {
    template <usize I, class... Ts>
    [[nodiscard]] static constexpr auto &get_unchecked(Variant<Ts...> &v) noexcept {
        return v.storage_.template get<I>();
    }

    template <usize I, class... Ts>
    [[nodiscard]] static constexpr const auto &get_unchecked(const Variant<Ts...> &v) noexcept {
        return v.storage_.template get<I>();
    }

    template <usize I, class... Ts>
    [[nodiscard]] static constexpr auto &&get_unchecked(Variant<Ts...> &&v) noexcept {
        return loia::move(v.storage_.template get<I>());
    }

    template <usize I, class... Ts>
    [[nodiscard]] static constexpr const auto &&get_unchecked(const Variant<Ts...> &&v) noexcept {
        return loia::move(v.storage_.template get<I>());
    }
};

} // namespace detail

template <class... Ts>
class Variant {
    static_assert(sizeof...(Ts) > 0, "loia::Variant requires at least one alternative");
    static_assert(sizeof...(Ts) < 65535, "loia::Variant supports at most 65534 alternatives");
    static_assert(((!is_reference_v<Ts> && !is_void_v<Ts> && !is_array_v<Ts>) && ...),
                  "loia::Variant alternatives cannot be references, void, or arrays");

    friend struct detail::VariantAccess;

    static constexpr usize kSize = sizeof...(Ts);
    using T0 = __type_pack_element<0, Ts...>;
    using IndexType = conditional_t<(kSize < 255), u8, u16>;
    static constexpr IndexType kValueless = static_cast<IndexType>(~IndexType{0});

    static constexpr bool kTrivialDtor = (is_trivially_destructible_v<Ts> && ...);
    static constexpr bool kCanCopyCtor = (is_copy_constructible_v<Ts> && ...);
    static constexpr bool kTrivialCopyCtor = kCanCopyCtor && (is_trivially_copy_constructible_v<Ts> && ...);
    static constexpr bool kCanMoveCtor = (is_move_constructible_v<Ts> && ...);
    static constexpr bool kTrivialMoveCtor = kCanMoveCtor && (is_trivially_move_constructible_v<Ts> && ...);
    static constexpr bool kCanCopyAssign = ((is_copy_constructible_v<Ts> && is_copy_assignable_v<Ts>) && ...);
    static constexpr bool kTrivialCopyAssign =
        kCanCopyAssign && kTrivialDtor && ((is_trivially_copy_constructible_v<Ts> && is_trivially_copy_assignable_v<Ts>) && ...);
    static constexpr bool kCanMoveAssign = ((is_move_constructible_v<Ts> && is_move_assignable_v<Ts>) && ...);
    static constexpr bool kTrivialMoveAssign =
        kCanMoveAssign && kTrivialDtor && ((is_trivially_move_constructible_v<Ts> && is_trivially_move_assignable_v<Ts>) && ...);

    using Storage = detail::VariantUnion<kTrivialDtor, Ts...>;

public:
    constexpr Variant() noexcept(is_nothrow_default_constructible_v<T0>)
        requires(is_default_constructible_v<T0>)
        : storage_(in_place_index<0>), index_(0) {}

    constexpr Variant(const Variant &)
        requires(kTrivialCopyCtor)
    = default;

    constexpr Variant(const Variant &other) noexcept((is_nothrow_copy_constructible_v<Ts> && ...))
        requires(kCanCopyCtor && !kTrivialCopyCtor)
        : storage_(), index_(kValueless) {
        if (!other.valueless_by_exception()) {
            detail::visit_index<void, kSize>(other.index_, [&]<usize I>() { construct_into_empty<I>(other.storage_.template get<I>()); });
        }
    }

    Variant(const Variant &)
        requires(!kCanCopyCtor)
    = delete;

    constexpr Variant(Variant &&)
        requires(kTrivialMoveCtor)
    = default;

    constexpr Variant(Variant &&other) noexcept((is_nothrow_move_constructible_v<Ts> && ...))
        requires(kCanMoveCtor && !kTrivialMoveCtor)
        : storage_(), index_(kValueless) {
        if (!other.valueless_by_exception()) {
            detail::visit_index<void, kSize>(other.index_,
                                             [&]<usize I>() { construct_into_empty<I>(loia::move(other.storage_.template get<I>())); });
        }
    }

    Variant(Variant &&)
        requires(!kCanMoveCtor)
    = delete;

    template <usize I, class... Args>
        requires(I < kSize && is_constructible_v<__type_pack_element<I, Ts...>, Args...>)
    constexpr explicit Variant(InPlaceIndexT<I>,
                               Args &&...args) noexcept(is_nothrow_constructible_v<__type_pack_element<I, Ts...>, Args...>)
        : storage_(in_place_index<I>, loia::forward<Args>(args)...), index_(static_cast<IndexType>(I)) {}

    template <class T, class... Args>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && is_constructible_v<T, Args...>)
    constexpr explicit Variant(InPlaceTypeT<T>, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : Variant(in_place_index<detail::variant_find_type_index<T, Ts...>()>, loia::forward<Args>(args)...) {}

    template <class T>
        requires(!SameAs<remove_cvref_t<T>, Variant> && !detail::is_in_place_type_v<remove_cvref_t<T>> &&
                 !detail::is_in_place_index_v<remove_cvref_t<T>> && detail::VariantHasBestAlt<T, Ts...> &&
                 is_constructible_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>, T>)
    constexpr Variant(T &&val) noexcept(is_nothrow_constructible_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>, T>)
        : storage_(in_place_index<detail::variant_best_alt_v<T, Ts...>>, loia::forward<T>(val)),
          index_(static_cast<IndexType>(detail::variant_best_alt_v<T, Ts...>)) {}

    constexpr ~Variant()
        requires(kTrivialDtor)
    = default;

    constexpr ~Variant() { destroy(); }

    constexpr Variant &operator=(const Variant &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Variant &
    operator=(const Variant &other) noexcept(((is_nothrow_copy_constructible_v<Ts> && is_nothrow_copy_assignable_v<Ts>) && ...))
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (other.valueless_by_exception()) {
            destroy();
            return *this;
        }
        if (index_ == other.index_) {
            detail::visit_index<void, kSize>(index_, [&]<usize I>() { storage_.template get<I>() = other.storage_.template get<I>(); });
        } else {
            detail::visit_index<void, kSize>(other.index_, [&]<usize I>() {
                using Ti = __type_pack_element<I, Ts...>;
                Ti tmp(other.storage_.template get<I>());
                destroy();
                if constexpr (is_move_constructible_v<Ti> &&
                              (is_nothrow_move_constructible_v<Ti> || !is_nothrow_copy_constructible_v<Ti>) ) {
                    construct_into_empty<I>(loia::move(tmp));
                } else {
                    construct_into_empty<I>(tmp);
                }
            });
        }
        return *this;
    }

    Variant &operator=(const Variant &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Variant &operator=(Variant &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Variant &operator=(Variant &&other) noexcept(((is_nothrow_move_constructible_v<Ts> && is_nothrow_move_assignable_v<Ts>) &&
                                                            ...))
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (other.valueless_by_exception()) {
            destroy();
            return *this;
        }
        if (index_ == other.index_) {
            detail::visit_index<void, kSize>(index_,
                                             [&]<usize I>() { storage_.template get<I>() = loia::move(other.storage_.template get<I>()); });
        } else {
            detail::visit_index<void, kSize>(other.index_, [&]<usize I>() {
                using Ti = __type_pack_element<I, Ts...>;
                Ti tmp(loia::move(other.storage_.template get<I>()));
                destroy();
                construct_into_empty<I>(loia::move(tmp));
            });
        }
        return *this;
    }

    Variant &operator=(Variant &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class T>
        requires(!SameAs<remove_cvref_t<T>, Variant> && detail::VariantHasBestAlt<T, Ts...> &&
                 is_constructible_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>, T> &&
                 is_assignable_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...> &, T>)
    constexpr Variant &
    operator=(T &&val) noexcept(is_nothrow_constructible_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>, T> &&
                                is_nothrow_assignable_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...> &, T> &&
                                (!is_move_constructible_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>> ||
                                 is_nothrow_move_constructible_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>) ) {
        constexpr usize kJ = detail::variant_best_alt_v<T, Ts...>;
        using Tj = __type_pack_element<kJ, Ts...>;
        if (index_ == static_cast<IndexType>(kJ)) {
            storage_.template get<kJ>() = loia::forward<T>(val);
        } else if constexpr (is_move_constructible_v<Tj>) {
            Tj tmp(loia::forward<T>(val));
            destroy();
            construct_into_empty<kJ>(loia::move(tmp));
        } else {
            destroy();
            construct_into_empty<kJ>(loia::forward<T>(val));
        }
        return *this;
    }

    template <usize I, class... Args>
        requires(I < kSize && is_constructible_v<__type_pack_element<I, Ts...>, Args...>)
    constexpr __type_pack_element<I, Ts...> &emplace(Args &&...args) noexcept(
        is_nothrow_constructible_v<__type_pack_element<I, Ts...>, Args...> &&
        (!is_move_constructible_v<__type_pack_element<I, Ts...>> || is_nothrow_move_constructible_v<__type_pack_element<I, Ts...>>) ) {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_move_constructible_v<Ti>) {
            Ti tmp(loia::forward<Args>(args)...);
            destroy();
            return construct_into_empty<I>(loia::move(tmp));
        } else {
            destroy();
            return construct_into_empty<I>(loia::forward<Args>(args)...);
        }
    }

    template <class T, class... Args>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && is_constructible_v<T, Args...>)
    constexpr T &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...> &&
                                                  (!is_move_constructible_v<T> || is_nothrow_move_constructible_v<T>) ) {
        return emplace<detail::variant_find_type_index<T, Ts...>()>(loia::forward<Args>(args)...);
    }

    [[nodiscard]] constexpr bool valueless_by_exception() const noexcept { return index_ == kValueless; }

    [[nodiscard]] constexpr usize index() const noexcept { return index_ == kValueless ? kVariantNpos : static_cast<usize>(index_); }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr bool is() const noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        return index() == kI;
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr T *get_if() noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        return index() == kI ? loia::addressof(storage_.template get<kI>()) : nullptr;
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr const T *get_if() const noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        return index() == kI ? loia::addressof(storage_.template get<kI>()) : nullptr;
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr T &as() & noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        detail::debug_assert(index() == kI);
        return storage_.template get<kI>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr const T &as() const & noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        detail::debug_assert(index() == kI);
        return storage_.template get<kI>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr T &&as() && noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        detail::debug_assert(index() == kI);
        return loia::move(storage_.template get<kI>());
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr const T &&as() const && noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        detail::debug_assert(index() == kI);
        return loia::move(storage_.template get<kI>());
    }

    constexpr void swap(Variant &other) noexcept(
        ((is_nothrow_move_constructible_v<Ts> && noexcept(detail::adl_swap_impl::adl_swap(loia::declval<Ts &>(), loia::declval<Ts &>()))) &&
         ...))
        requires(((is_move_constructible_v<Ts> && requires(Ts &a, Ts &b) { detail::adl_swap_impl::adl_swap(a, b); }) && ...))
    {
        if (this == loia::addressof(other)) return;
        if (valueless_by_exception() && other.valueless_by_exception()) return;
        if (index_ == other.index_) {
            detail::visit_index<void, kSize>(
                index_, [&]<usize I>() { detail::adl_swap_impl::adl_swap(storage_.template get<I>(), other.storage_.template get<I>()); });
            return;
        }
        if (valueless_by_exception()) {
            detail::visit_index<void, kSize>(other.index_,
                                             [&]<usize I>() { construct_into_empty<I>(loia::move(other.storage_.template get<I>())); });
            other.destroy();
            return;
        }
        if (other.valueless_by_exception()) {
            detail::visit_index<void, kSize>(
                index_, [&]<usize I>() { other.template construct_into_empty<I>(loia::move(storage_.template get<I>())); });
            destroy();
            return;
        }
        Variant tmp(loia::move(other));
        other.destroy();
        detail::visit_index<void, kSize>(
            index_, [&]<usize I>() { other.template construct_into_empty<I>(loia::move(storage_.template get<I>())); });
        destroy();
        detail::visit_index<void, kSize>(tmp.index_,
                                         [&]<usize I>() { construct_into_empty<I>(loia::move(tmp.storage_.template get<I>())); });
    }

private:
    constexpr void destroy() noexcept {
        if (!valueless_by_exception()) {
            if constexpr (!kTrivialDtor) {
                detail::visit_index<void, kSize>(index_, [&]<usize I>() { storage_.template destroy<I>(); });
            }
            index_ = kValueless;
        }
    }

    template <usize I, class... Args>
    constexpr __type_pack_element<I, Ts...> &
    construct_into_empty(Args &&...args) noexcept(is_nothrow_constructible_v<__type_pack_element<I, Ts...>, Args...>) {
        index_ = kValueless;
        if consteval {
            if constexpr (kTrivialMoveAssign) {
                storage_ = Storage(in_place_index<I>, loia::forward<Args>(args)...);
                index_ = static_cast<IndexType>(I);
                return storage_.template get<I>();
            }
        }
        __type_pack_element<I, Ts...> &ref = storage_.template construct<I>(loia::forward<Args>(args)...);
        index_ = static_cast<IndexType>(I);
        return ref;
    }

    Storage storage_;
    IndexType index_;
};

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr bool holds_alternative(const Variant<Ts...> &v) noexcept {
    return v.template is<T>();
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr variant_alternative_t<I, Variant<Ts...>> &get(Variant<Ts...> &v) noexcept {
    if (v.index() != I) __builtin_trap();
    return detail::VariantAccess::template get_unchecked<I>(v);
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr const variant_alternative_t<I, Variant<Ts...>> &get(const Variant<Ts...> &v) noexcept {
    if (v.index() != I) __builtin_trap();
    return detail::VariantAccess::template get_unchecked<I>(v);
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr variant_alternative_t<I, Variant<Ts...>> &&get(Variant<Ts...> &&v) noexcept {
    if (v.index() != I) __builtin_trap();
    return detail::VariantAccess::template get_unchecked<I>(loia::move(v));
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr const variant_alternative_t<I, Variant<Ts...>> &&get(const Variant<Ts...> &&v) noexcept {
    if (v.index() != I) __builtin_trap();
    return detail::VariantAccess::template get_unchecked<I>(loia::move(v));
}

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr T &get(Variant<Ts...> &v) noexcept {
    return loia::get<detail::variant_find_type_index<T, Ts...>()>(v);
}

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr const T &get(const Variant<Ts...> &v) noexcept {
    return loia::get<detail::variant_find_type_index<T, Ts...>()>(v);
}

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr T &&get(Variant<Ts...> &&v) noexcept {
    return loia::get<detail::variant_find_type_index<T, Ts...>()>(loia::move(v));
}

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr const T &&get(const Variant<Ts...> &&v) noexcept {
    return loia::get<detail::variant_find_type_index<T, Ts...>()>(loia::move(v));
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr variant_alternative_t<I, Variant<Ts...>> *get_if(Variant<Ts...> *v) noexcept {
    if (v == nullptr || v->index() != I) return nullptr;
    return loia::addressof(detail::VariantAccess::template get_unchecked<I>(*v));
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr const variant_alternative_t<I, Variant<Ts...>> *get_if(const Variant<Ts...> *v) noexcept {
    if (v == nullptr || v->index() != I) return nullptr;
    return loia::addressof(detail::VariantAccess::template get_unchecked<I>(*v));
}

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr T *get_if(Variant<Ts...> *v) noexcept {
    return loia::get_if<detail::variant_find_type_index<T, Ts...>()>(v);
}

template <class T, class... Ts>
    requires(detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr const T *get_if(const Variant<Ts...> *v) noexcept {
    return loia::get_if<detail::variant_find_type_index<T, Ts...>()>(v);
}

namespace detail {

template <usize I, class Var>
using visit_alt_ref_t = decltype(VariantAccess::template get_unchecked<I>(loia::declval<Var>()));

template <bool RequireExact, class R, class BranchRet>
inline constexpr bool visit_branch_return_ok_v =
    RequireExact ?
        is_same_v<R, BranchRet> :
        (is_void_v<R> || (is_convertible_v<BranchRet, R> && (!is_reference_v<R> || !reference_converts_from_temporary_v<R, BranchRet>) ));

template <class...>
struct VisitTypeList {};

template <bool RequireExact, class R, class Visitor, class BoundList, class... RestVars>
struct VisitCheck;

template <bool RequireExact, class R, class Visitor, class... BoundArgs>
struct VisitCheck<RequireExact, R, Visitor, VisitTypeList<BoundArgs...>> {
    static constexpr bool value = [] {
        if constexpr (!is_invocable_v<Visitor, BoundArgs...>) {
            return false;
        } else {
            return visit_branch_return_ok_v<RequireExact, R, invoke_result_t<Visitor, BoundArgs...>>;
        }
    }();
};

template <bool RequireExact, class R, class Visitor, class... BoundArgs, class V1, class... RestVars>
struct VisitCheck<RequireExact, R, Visitor, VisitTypeList<BoundArgs...>, V1, RestVars...> {
    template <usize... Is>
    static constexpr bool check_all(IndexSeq<Is...>) noexcept {
        return (VisitCheck<RequireExact, R, Visitor, VisitTypeList<BoundArgs..., visit_alt_ref_t<Is, V1>>, RestVars...>::value && ...);
    }

    static constexpr bool value = check_all(MakeIndexSeq<variant_size_v<remove_cvref_t<V1>>>{});
};

template <bool RequireExact, class R, class Visitor, class V1, class... Rest>
constexpr R visit_multi(Visitor &&vis, V1 &&v1, Rest &&...rest) {
    if (v1.valueless_by_exception()) __builtin_trap();
    constexpr usize kN = variant_size_v<remove_cvref_t<V1>>;
    return visit_index<R, kN>(v1.index(), [&]<usize I>() -> R {
        if constexpr (sizeof...(Rest) == 0) {
            using BranchRet = invoke_result_t<Visitor, decltype(VariantAccess::template get_unchecked<I>(loia::forward<V1>(v1)))>;
            if constexpr (RequireExact) {
                static_assert(SameAs<R, BranchRet>,
                              "loia::visit visitor must return the exact same type and value category for all alternatives");
            } else if constexpr (is_reference_v<R>) {
                static_assert(!reference_converts_from_temporary_v<R, BranchRet>,
                              "loia::visit<R> cannot bind a reference return type to a temporary");
            }
            if constexpr (is_void_v<R>) {
                loia::invoke(loia::forward<Visitor>(vis), VariantAccess::template get_unchecked<I>(loia::forward<V1>(v1)));
                return;
            } else {
                return loia::invoke(loia::forward<Visitor>(vis), VariantAccess::template get_unchecked<I>(loia::forward<V1>(v1)));
            }
        } else {
            decltype(auto) elem = VariantAccess::template get_unchecked<I>(loia::forward<V1>(v1));
            auto bound = [&]<class... TailArgs>(TailArgs &&...tail_args) -> decltype(auto) {
                return loia::invoke(loia::forward<Visitor>(vis), static_cast<decltype(elem)>(elem), loia::forward<TailArgs>(tail_args)...);
            };
            return visit_multi<RequireExact, R>(bound, loia::forward<Rest>(rest)...);
        }
    });
}

} // namespace detail

template <class Visitor>
    requires(is_invocable_v<Visitor>)
constexpr decltype(auto) visit(Visitor &&vis) {
    return loia::invoke(loia::forward<Visitor>(vis));
}

template <class Visitor, class... Vars>
    requires(sizeof...(Vars) >= 1 && (detail::is_variant_v<remove_cvref_t<Vars>> && ...) &&
             is_invocable_v<Visitor, detail::visit_alt_ref_t<0, Vars>...> &&
             detail::VisitCheck<true, invoke_result_t<Visitor, detail::visit_alt_ref_t<0, Vars>...>, Visitor, detail::VisitTypeList<>,
                                Vars...>::value)
constexpr decltype(auto) visit(Visitor &&vis, Vars &&...vars) {
    using R = invoke_result_t<Visitor, detail::visit_alt_ref_t<0, Vars>...>;
    return detail::visit_multi<true, R>(loia::forward<Visitor>(vis), loia::forward<Vars>(vars)...);
}

template <class R, class Visitor>
    requires(is_invocable_v<Visitor> && detail::visit_branch_return_ok_v<false, R, invoke_result_t<Visitor>>)
constexpr R visit(Visitor &&vis) {
    if constexpr (is_reference_v<R>) {
        static_assert(!reference_converts_from_temporary_v<R, invoke_result_t<Visitor>>,
                      "loia::visit<R> cannot bind a reference return type to a temporary");
    }
    if constexpr (is_void_v<R>) {
        loia::invoke(loia::forward<Visitor>(vis));
        return;
    } else {
        return loia::invoke(loia::forward<Visitor>(vis));
    }
}

template <class R, class Visitor, class... Vars>
    requires(sizeof...(Vars) >= 1 && (detail::is_variant_v<remove_cvref_t<Vars>> && ...) &&
             detail::VisitCheck<false, R, Visitor, detail::VisitTypeList<>, Vars...>::value)
constexpr R visit(Visitor &&vis, Vars &&...vars) {
    return detail::visit_multi<false, R>(loia::forward<Visitor>(vis), loia::forward<Vars>(vars)...);
}

template <class... Ts>
    requires requires(Variant<Ts...> &a, Variant<Ts...> &b) { a.swap(b); }
constexpr void swap(Variant<Ts...> &lhs, Variant<Ts...> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class... Ts>
    requires((requires(const Ts &a, const Ts &b) {
                 { a == b } -> ConvertibleTo<bool>;
             }) && ...)
[[nodiscard]] constexpr bool operator==(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) {
    if (lhs.index() != rhs.index()) return false;
    if (lhs.valueless_by_exception()) return true;
    return detail::visit_index<bool, sizeof...(Ts)>(lhs.index(), [&]<usize I>() -> bool {
        return static_cast<bool>(detail::VariantAccess::template get_unchecked<I>(lhs) ==
                                 detail::VariantAccess::template get_unchecked<I>(rhs));
    });
}

template <class... Ts>
    requires((requires(const Ts &a, const Ts &b) {
                 { a == b } -> ConvertibleTo<bool>;
             }) && ...)
[[nodiscard]] constexpr bool operator!=(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) {
    return !(lhs == rhs);
}

template <class... Ts>
    requires((requires(const Ts &a, const Ts &b) {
                 { a < b } -> ConvertibleTo<bool>;
             }) && ...)
[[nodiscard]] constexpr bool operator<(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) {
    if (rhs.valueless_by_exception()) return false;
    if (lhs.valueless_by_exception()) return true;
    if (lhs.index() < rhs.index()) return true;
    if (lhs.index() > rhs.index()) return false;
    return detail::visit_index<bool, sizeof...(Ts)>(lhs.index(), [&]<usize I>() -> bool {
        return static_cast<bool>(detail::VariantAccess::template get_unchecked<I>(lhs) <
                                 detail::VariantAccess::template get_unchecked<I>(rhs));
    });
}

template <class... Ts>
    requires((requires(const Ts &a, const Ts &b) {
                 { a < b } -> ConvertibleTo<bool>;
             }) && ...)
[[nodiscard]] constexpr bool operator<=(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) {
    return !(rhs < lhs);
}

template <class... Ts>
    requires((requires(const Ts &a, const Ts &b) {
                 { a < b } -> ConvertibleTo<bool>;
             }) && ...)
[[nodiscard]] constexpr bool operator>(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) {
    return rhs < lhs;
}

template <class... Ts>
    requires((requires(const Ts &a, const Ts &b) {
                 { a < b } -> ConvertibleTo<bool>;
             }) && ...)
[[nodiscard]] constexpr bool operator>=(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) {
    return !(lhs < rhs);
}

template <class... Ts>
struct IsTriviallyRelocatable<Variant<Ts...>> : bool_constant<(is_trivially_relocatable_v<Ts> && ...)> {};

} // namespace loia
