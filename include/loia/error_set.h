#pragma once

#include "loia/traits.h"
#include "loia/utility.h"
#include "loia/variant.h"

namespace loia {

namespace detail {

template <class... Ts>
inline constexpr bool error_set_all_unique_v = ((variant_type_count_v<Ts, Ts...> == 1) && ...);

} // namespace detail

template <class T>
concept ErrorSetElement = SingleObjectType<T> && !is_never_v<T>;

template <class... Es>
concept ValidErrorSetTypes = sizeof...(Es) > 0 && sizeof...(Es) < 65535 && detail::error_set_all_unique_v<Es...> &&
                             (ErrorSetElement<Es> && ...);

template <class... Es>
    requires ValidErrorSetTypes<Es...>
class ErrorSet;

namespace detail {

template <class T>
inline constexpr bool is_error_set_v = false;

template <class... Es>
    requires ValidErrorSetTypes<Es...>
inline constexpr bool is_error_set_v<ErrorSet<Es...>> = true;

// Map a source error alternative SrcAlt (with value-category ref SrcRef) into ErrorSet<Dsts...>:
// prefers exact type match (preserving cv), then cv-stripped match, then Variant overload resolution.
template <class SrcAlt, class SrcRef, class... Dsts>
consteval usize error_set_target_index() {
    if constexpr (variant_type_count_v<SrcAlt, Dsts...> == 1) {
        return variant_find_type_index<SrcAlt, Dsts...>();
    } else if constexpr (variant_type_count_v<remove_cv_t<SrcAlt>, Dsts...> == 1) {
        return variant_find_type_index<remove_cv_t<SrcAlt>, Dsts...>();
    } else if constexpr (VariantHasBestAlt<SrcRef, Dsts...>) {
        return variant_best_alt_v<SrcRef, Dsts...>;
    } else {
        return kVariantNpos;
    }
}

template <class SrcAlt, class SrcRef, class... Dsts>
consteval bool error_set_elem_constructible() {
    constexpr usize kIdx = error_set_target_index<SrcAlt, SrcRef, Dsts...>();
    if constexpr (kIdx == kVariantNpos) {
        return false;
    } else {
        return is_constructible_v<__type_pack_element<kIdx, Dsts...>, SrcRef>;
    }
}

template <class SrcAlt, class SrcRef, class... Dsts>
consteval bool error_set_elem_convertible() {
    constexpr usize kIdx = error_set_target_index<SrcAlt, SrcRef, Dsts...>();
    if constexpr (kIdx == kVariantNpos) {
        return false;
    } else {
        return is_convertible_v<SrcRef, __type_pack_element<kIdx, Dsts...>>;
    }
}

template <class SrcAlt, class SrcRef, class... Dsts>
consteval bool error_set_elem_nothrow() {
    constexpr usize kIdx = error_set_target_index<SrcAlt, SrcRef, Dsts...>();
    if constexpr (kIdx == kVariantNpos) {
        return false;
    } else {
        return is_nothrow_constructible_v<__type_pack_element<kIdx, Dsts...>, SrcRef>;
    }
}

template <class... Ts>
struct ErrorSetList {};

template <class List>
struct ErrorSetFromList;

template <class... Es>
    requires ValidErrorSetTypes<Es...>
struct ErrorSetFromList<ErrorSetList<Es...>> {
    using type = ErrorSet<Es...>;
};

template <class List, class T>
struct ErrorSetAppendUnique;

template <class... Es, class T>
struct ErrorSetAppendUnique<ErrorSetList<Es...>, T> {
    using type = conditional_t<(is_same_v<T, Es> || ...), ErrorSetList<Es...>, ErrorSetList<Es..., T>>;
};

template <class Acc, class... Items>
struct ErrorSetMerge;

template <class Acc>
struct ErrorSetMerge<Acc> {
    using type = Acc;
};

template <class Acc, class Head, class... Tail>
struct ErrorSetMerge<Acc, Head, Tail...> {
    using Next = typename ErrorSetAppendUnique<Acc, Head>::type;
    using type = typename ErrorSetMerge<Next, Tail...>::type;
};

template <class Acc, class... Inner, class... Tail>
    requires ValidErrorSetTypes<Inner...>
struct ErrorSetMerge<Acc, ErrorSet<Inner...>, Tail...> {
    using Next = typename ErrorSetMerge<Acc, Inner...>::type;
    using type = typename ErrorSetMerge<Next, Tail...>::type;
};

} // namespace detail

// Type-level union of ErrorSet instantiations and/or bare error types (deduplicated, order-preserving).
template <class... Items>
using ErrorSetUnion = typename detail::ErrorSetFromList<typename detail::ErrorSetMerge<detail::ErrorSetList<>, Items...>::type>::type;

// Discriminated union of unique error types with automatic subset/reordered set widening.
// Stores a loia::Variant<Es...>, inheriting 1-byte storage for empty error sets, balanced
// binary-tree storage for payload errors, and switch-based visitation.
template <class... Es>
    requires ValidErrorSetTypes<Es...>
class ErrorSet {
    template <class... Gs>
        requires ValidErrorSetTypes<Gs...>
    friend class ErrorSet;

public:
    using variant_type = Variant<Es...>;
    static constexpr usize kSize = sizeof...(Es);

    constexpr ErrorSet() noexcept(is_nothrow_default_constructible_v<variant_type>)
        requires(is_default_constructible_v<variant_type>)
    = default;

    constexpr ErrorSet(const ErrorSet &) = default;
    constexpr ErrorSet(ErrorSet &&) = default;
    constexpr ErrorSet &operator=(const ErrorSet &) = default;
    constexpr ErrorSet &operator=(ErrorSet &&) = default;
    constexpr ~ErrorSet() = default;

    template <usize I, class... Args>
        requires(I < kSize && is_constructible_v<__type_pack_element<I, Es...>, Args...>)
    constexpr explicit ErrorSet(InPlaceIndexT<I>,
                                Args &&...args) noexcept(is_nothrow_constructible_v<__type_pack_element<I, Es...>, Args...>)
        : storage_(in_place_index<I>, loia::forward<Args>(args)...) {}

    template <class E, class... Args>
        requires(detail::variant_type_count_v<E, Es...> == 1 && is_constructible_v<E, Args...>)
    constexpr explicit ErrorSet(InPlaceTypeT<E>, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : storage_(in_place_type<E>, loia::forward<Args>(args)...) {}

    // Bare error construction (e.g. ErrA -> ErrorSet<ErrA, ErrB>).
    template <class T>
        requires(!SameAs<remove_cvref_t<T>, ErrorSet> && !detail::is_error_set_v<remove_cvref_t<T>> &&
                 !detail::is_in_place_type_v<remove_cvref_t<T>> && !detail::is_in_place_index_v<remove_cvref_t<T>> &&
                 detail::error_set_elem_constructible<remove_reference_t<T>, T, Es...>())
    constexpr explicit(!detail::error_set_elem_convertible<remove_reference_t<T>, T, Es...>())
        ErrorSet(T &&err) noexcept(detail::error_set_elem_nothrow<remove_reference_t<T>, T, Es...>())
        : storage_(in_place_index<detail::error_set_target_index<remove_reference_t<T>, T, Es...>()>, loia::forward<T>(err)) {}

    // Subset / reordered ErrorSet widening (e.g. ErrorSet<B> -> ErrorSet<A, B, C>).
    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, const Gs &, Es...>() && ...))
    constexpr explicit(!(detail::error_set_elem_convertible<Gs, const Gs &, Es...>() && ...))
        ErrorSet(const ErrorSet<Gs...> &other) noexcept((detail::error_set_elem_nothrow<Gs, const Gs &, Es...>() && ...))
        : storage_(construct_from_subset(other)) {}

    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, Gs &&, Es...>() && ...))
    constexpr explicit(!(detail::error_set_elem_convertible<Gs, Gs &&, Es...>() && ...))
        ErrorSet(ErrorSet<Gs...> &&other) noexcept((detail::error_set_elem_nothrow<Gs, Gs &&, Es...>() && ...))
        : storage_(construct_from_subset(loia::move(other))) {}

    template <class T>
        requires(!SameAs<remove_cvref_t<T>, ErrorSet> && !detail::is_error_set_v<remove_cvref_t<T>> &&
                 detail::error_set_elem_constructible<remove_reference_t<T>, T, Es...>() &&
                 is_assignable_v<__type_pack_element<detail::error_set_target_index<remove_reference_t<T>, T, Es...>(), Es...> &, T>)
    constexpr ErrorSet &operator=(T &&err) noexcept(
        is_nothrow_assignable_v<__type_pack_element<detail::error_set_target_index<remove_reference_t<T>, T, Es...>(), Es...> &, T> &&
        noexcept(loia::declval<variant_type &>().template emplace<detail::error_set_target_index<remove_reference_t<T>, T, Es...>()>(
            loia::forward<T>(err)))) {
        constexpr usize kTarget = detail::error_set_target_index<remove_reference_t<T>, T, Es...>();
        if (storage_.index() == kTarget) {
            storage_.template as<kTarget>() = loia::forward<T>(err);
        } else {
            storage_.template emplace<kTarget>(loia::forward<T>(err));
        }
        return *this;
    }

    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, const Gs &, Es...>() && ...) && is_move_assignable_v<variant_type>)
    constexpr ErrorSet &operator=(const ErrorSet<Gs...> &other) noexcept((detail::error_set_elem_nothrow<Gs, const Gs &, Es...>() && ...)) {
        storage_ = construct_from_subset(other);
        return *this;
    }

    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, Gs &&, Es...>() && ...) && is_move_assignable_v<variant_type>)
    constexpr ErrorSet &operator=(ErrorSet<Gs...> &&other) noexcept((detail::error_set_elem_nothrow<Gs, Gs &&, Es...>() && ...)) {
        storage_ = construct_from_subset(loia::move(other));
        return *this;
    }

    template <usize I, class... Args>
        requires(I < kSize && is_constructible_v<__type_pack_element<I, Es...>, Args...>)
    constexpr __type_pack_element<I, Es...> &
    emplace(Args &&...args) noexcept(noexcept(storage_.template emplace<I>(loia::forward<Args>(args)...))) {
        return storage_.template emplace<I>(loia::forward<Args>(args)...);
    }

    template <class E, class... Args>
        requires(detail::variant_type_count_v<E, Es...> == 1 && is_constructible_v<E, Args...>)
    constexpr E &emplace(Args &&...args) noexcept(noexcept(storage_.template emplace<E>(loia::forward<Args>(args)...))) {
        return storage_.template emplace<E>(loia::forward<Args>(args)...);
    }

    [[nodiscard]] constexpr usize index() const noexcept { return storage_.index(); }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr bool is() const noexcept {
        return storage_.template is<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr bool is() const noexcept {
        return storage_.template is<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr bool holds() const noexcept {
        return storage_.template holds<E>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> *get_if() noexcept {
        return storage_.template get_if<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> *get_if() const noexcept {
        return storage_.template get_if<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E *get_if() noexcept {
        return storage_.template get_if<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E *get_if() const noexcept {
        return storage_.template get_if<E>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &as() & noexcept {
        return storage_.template as<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &as() const & noexcept {
        return storage_.template as<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &&as() && noexcept {
        return loia::move(storage_).template as<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &&as() const && noexcept {
        return loia::move(storage_).template as<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &as() & noexcept {
        return storage_.template as<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &as() const & noexcept {
        return storage_.template as<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &&as() && noexcept {
        return loia::move(storage_).template as<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &&as() const && noexcept {
        return loia::move(storage_).template as<E>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &get() & noexcept {
        return storage_.template get<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &get() const & noexcept {
        return storage_.template get<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &&get() && noexcept {
        return loia::move(storage_).template get<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &&get() const && noexcept {
        return loia::move(storage_).template get<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &get() & noexcept {
        return storage_.template get<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &get() const & noexcept {
        return storage_.template get<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &&get() && noexcept {
        return loia::move(storage_).template get<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &&get() const && noexcept {
        return loia::move(storage_).template get<E>();
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit(Visitor &&vis) & {
        return storage_.visit(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit(Visitor &&vis) const & {
        return storage_.visit(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit(Visitor &&vis) && {
        return loia::move(storage_).visit(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit(Visitor &&vis) const && {
        return loia::move(storage_).visit(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit(Visitor &&vis) & {
        return storage_.template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit(Visitor &&vis) const & {
        return storage_.template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit(Visitor &&vis) && {
        return loia::move(storage_).template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit(Visitor &&vis) const && {
        return loia::move(storage_).template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit_with_index(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) & {
        return storage_.visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit_with_index(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) const & {
        return storage_.visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit_with_index(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) && {
        return loia::move(storage_).visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit_with_index(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) const && {
        return loia::move(storage_).visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit_with_index(Visitor &&vis) & {
        return storage_.template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit_with_index(Visitor &&vis) const & {
        return storage_.template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit_with_index(Visitor &&vis) && {
        return loia::move(storage_).template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit_with_index(Visitor &&vis) const && {
        return loia::move(storage_).template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    [[nodiscard]] constexpr variant_type &as_variant() & noexcept { return storage_; }

    [[nodiscard]] constexpr const variant_type &as_variant() const & noexcept { return storage_; }

    [[nodiscard]] constexpr variant_type &&as_variant() && noexcept { return loia::move(storage_); }

    [[nodiscard]] constexpr const variant_type &&as_variant() const && noexcept { return loia::move(storage_); }

    constexpr void swap(ErrorSet &other) noexcept(noexcept(storage_.swap(other.storage_)))
        requires requires(variant_type &a, variant_type &b) { a.swap(b); }
    {
        storage_.swap(other.storage_);
    }

    friend constexpr bool operator==(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowEqComparable<variant_type>)
    {
        return lhs.storage_ == rhs.storage_;
    }

    friend constexpr bool operator!=(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowEqComparable<variant_type>)
    {
        return !(lhs == rhs);
    }

    friend constexpr bool operator<(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return lhs.storage_ < rhs.storage_;
    }

    friend constexpr bool operator<=(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return !(rhs < lhs);
    }

    friend constexpr bool operator>(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return rhs < lhs;
    }

    friend constexpr bool operator>=(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return !(lhs < rhs);
    }

private:
    template <class... Gs>
        requires ValidErrorSetTypes<Gs...>
    static constexpr variant_type
    construct_from_subset(const ErrorSet<Gs...> &other) noexcept((detail::error_set_elem_nothrow<Gs, const Gs &, Es...>() && ...)) {
        return detail::visit_index<variant_type, sizeof...(Gs)>(other.index(), [&]<usize I>() -> variant_type {
            using G = __type_pack_element<I, Gs...>;
            constexpr usize kTarget = detail::error_set_target_index<G, const G &, Es...>();
            return variant_type(in_place_index<kTarget>, other.template as<I>());
        });
    }

    template <class... Gs>
        requires ValidErrorSetTypes<Gs...>
    static constexpr variant_type
    construct_from_subset(ErrorSet<Gs...> &&other) noexcept((detail::error_set_elem_nothrow<Gs, Gs &&, Es...>() && ...)) {
        return detail::visit_index<variant_type, sizeof...(Gs)>(other.index(), [&]<usize I>() -> variant_type {
            using G = __type_pack_element<I, Gs...>;
            constexpr usize kTarget = detail::error_set_target_index<G, G &&, Es...>();
            return variant_type(in_place_index<kTarget>, loia::move(other).template as<I>());
        });
    }

    variant_type storage_;
};

template <class... Es, class E>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator==(const ErrorSet<Es...> &set, const E &err) noexcept {
    const E *p = set.template get_if<E>();
    return p != nullptr && static_cast<bool>(*p == err);
}

template <class E, class... Es>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator==(const E &err, const ErrorSet<Es...> &set) noexcept {
    return set == err;
}

template <class... Es, class E>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator!=(const ErrorSet<Es...> &set, const E &err) noexcept {
    return !(set == err);
}

template <class E, class... Es>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator!=(const E &err, const ErrorSet<Es...> &set) noexcept {
    return !(set == err);
}

template <class... Es>
    requires(ValidErrorSetTypes<Es...> && requires(ErrorSet<Es...> &a, ErrorSet<Es...> &b) { a.swap(b); })
constexpr void swap(ErrorSet<Es...> &lhs, ErrorSet<Es...> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class... Es>
    requires ValidErrorSetTypes<Es...>
struct IsTriviallyRelocatable<ErrorSet<Es...>> : bool_constant<(is_trivially_relocatable_v<Es> && ...)> {};

} // namespace loia
