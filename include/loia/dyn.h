#pragma once

#include "loia/alloc.h"
#include "loia/box.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

// Unsized-like tag wrapper for fat-pointer trait objects (e.g. loia::Box<loia::Dyn<MyTrait>>).
template <class Trait>
struct Dyn {
    using trait_type = Trait;

    Dyn() = delete;
};

namespace detail {

template <class T>
inline constexpr bool is_dyn_v = false;

template <class Trait>
inline constexpr bool is_dyn_v<Dyn<Trait>> = true;

} // namespace detail

// A trait defines a trivially destructible VTable struct (with `template <class T> static consteval VTable make() noexcept`)
// and a stateless, trivially copyable/destructible, non-final Interface struct whose deducing-this methods forward through
// `self.vtable()` and `self.data()`.
template <class Trait>
concept DynTrait = SingleObjectType<Trait> && !is_const_v<Trait> && !is_volatile_v<Trait> && !detail::is_dyn_v<Trait> &&
                   requires {
                       typename Trait::VTable;
                       typename Trait::Interface;
                   } && is_trivially_destructible_v<typename Trait::VTable> && is_class_v<typename Trait::Interface> &&
                   !is_final_v<typename Trait::Interface> && detail::is_stateless_empty_v<typename Trait::Interface>;

// Constraint for mutating methods on a Trait::Interface (`this DynMutable auto &&self`).
template <class Self>
concept DynMutable = !remove_cvref_t<Self>::is_const;

template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
class DynRef;

namespace detail {

template <class T>
inline constexpr bool is_dyn_handle_v = false;

template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
inline constexpr bool is_dyn_handle_v<DynRef<Trait>> = true;

template <DynTrait Trait>
inline constexpr bool is_dyn_handle_v<Box<Dyn<Trait>>> = true;

} // namespace detail

template <class T, class Trait>
concept DynImpl = DynTrait<Trait> && SingleObjectType<T> && !is_const_v<T> && !is_volatile_v<T> && !detail::is_dyn_v<T> &&
                  !detail::is_dyn_handle_v<T> && requires {
                      { Trait::VTable::template make<T>() } -> SameAs<typename Trait::VTable>;
                  };

namespace detail {

template <DynTrait Trait, class T>
    requires DynImpl<T, Trait>
inline constexpr typename Trait::VTable dyn_vtable_v = Trait::VTable::template make<T>();

template <DynTrait Trait>
struct DynBoxVTable {
    // Methods vtable at offset 0 so reborrowing Box<Dyn<Trait>> -> DynRef<[const] Trait> needs zero offset adjustment.
    typename Trait::VTable methods;
    void (*destroy)(void *) noexcept;
};

template <class T>
void dyn_box_destroy(void *p) noexcept {
    static_assert(is_nothrow_destructible_v<T>, "loia::Box<loia::Dyn<...>> forbids throwing destructors");
    auto *obj = static_cast<T *>(p);
    loia::destroy_at(obj);
    loia::free_bytes(obj, sizeof(T), alignof(T));
}

template <DynTrait Trait, class T>
    requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
inline constexpr DynBoxVTable<Trait> dyn_box_vtable_v{
    Trait::VTable::template make<T>(),
    &dyn_box_destroy<T>,
};

template <class View>
struct DynArrowProxy {
    View view;

    constexpr View *operator->() noexcept { return loia::addressof(view); }
};

} // namespace detail

// Non-null, trivially copyable 16-byte fat pointer view over any type implementing Trait.
// Use DynRef<const Trait> for read-only views and DynRef<Trait> for mutable views.
template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
class DynRef : public remove_const_t<Trait>::Interface {
    template <class OtherTrait>
        requires DynTrait<remove_const_t<OtherTrait>> && (!is_volatile_v<OtherTrait>)
    friend class DynRef;
    friend class Optional<DynRef<Trait>>;
    friend struct Box<Dyn<remove_const_t<Trait>>>;

public:
    using trait_type = remove_const_t<Trait>;
    using vtable_type = typename trait_type::VTable;
    static constexpr bool is_const = is_const_v<Trait>;
    using data_ptr_type = conditional_t<is_const, const void *, void *>;

    DynRef() = delete;

    constexpr DynRef(const DynRef &) noexcept = default;
    constexpr DynRef &operator=(const DynRef &) noexcept = default;

    template <class T>
        requires(!is_const && DynImpl<T, trait_type>)
    constexpr DynRef(T &obj [[clang::lifetimebound]]) noexcept
        : data_(loia::addressof(obj)), vtable_(&detail::dyn_vtable_v<trait_type, T>) {}

    template <class T>
        requires(is_const && DynImpl<T, trait_type>)
    constexpr DynRef(const T &obj [[clang::lifetimebound]]) noexcept
        : data_(loia::addressof(obj)), vtable_(&detail::dyn_vtable_v<trait_type, T>) {}

    template <class T>
        requires(is_const && DynImpl<T, trait_type>)
    DynRef(const T &&) = delete;

    // Supports qualification conversion (DynRef<T> -> DynRef<const T>) and supertrait upcast
    // whenever SubTrait::VTable inherits publicly and unambiguously from BaseTrait::VTable.
    template <class OtherTrait>
        requires(!SameAs<OtherTrait, Trait> && (is_const || !is_const_v<OtherTrait>) &&
                 (SameAs<trait_type, remove_const_t<OtherTrait>> ||
                  is_convertible_v<const typename remove_const_t<OtherTrait>::VTable *, const vtable_type *>) )
    constexpr DynRef(DynRef<OtherTrait> other) noexcept : data_(other.data()), vtable_(static_cast<const vtable_type *>(other.vtable())) {}

    [[nodiscard]] static constexpr DynRef from_raw(data_ptr_type data, const vtable_type *vtable) noexcept {
        detail::debug_assert(data != nullptr && vtable != nullptr);
        return DynRef(data, vtable);
    }

    [[nodiscard]] constexpr data_ptr_type data() const noexcept {
        detail::debug_assert(vtable_ != nullptr);
        return data_;
    }

    [[nodiscard]] constexpr const vtable_type *vtable() const noexcept {
        detail::debug_assert(vtable_ != nullptr);
        return vtable_;
    }

    constexpr void swap(DynRef &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(vtable_, other.vtable_);
    }

private:
    struct NicheEmptyTag {};

    constexpr explicit DynRef(NicheEmptyTag) noexcept : data_(nullptr), vtable_(nullptr) {}

    constexpr DynRef(data_ptr_type data, const vtable_type *vtable) noexcept : data_(data), vtable_(vtable) {}

    data_ptr_type data_;
    const vtable_type *vtable_;
};

template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
constexpr void swap(DynRef<Trait> &lhs, DynRef<Trait> &rhs) noexcept {
    lhs.swap(rhs);
}

// Niche-optimized Optional<DynRef<[const] Trait>> reusing vtable_ == nullptr (sizeof == 2 * sizeof(void *)).
template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
class Optional<DynRef<Trait>> {
    template <class U>
    friend class Optional;

public:
    using value_type = DynRef<Trait>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() noexcept = default;

    constexpr Optional(DynRef<Trait> ref) noexcept : ref_(ref) {}

    constexpr explicit Optional(InPlaceT, DynRef<Trait> ref) noexcept : ref_(ref) {}

    template <class OtherTrait>
        requires(!SameAs<OtherTrait, Trait> && is_convertible_v<DynRef<OtherTrait>, DynRef<Trait>>)
    constexpr Optional(Optional<DynRef<OtherTrait>> other) noexcept
        : ref_(other.has_value() ? DynRef<Trait>(*other) : DynRef<Trait>(typename DynRef<Trait>::NicheEmptyTag{})) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> && !SameAs<remove_cvref_t<U>, InPlaceT> &&
                 !SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_convertible_v<U &&, DynRef<Trait>>)
    constexpr Optional(U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>)
        : ref_(loia::forward<U>(u)) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> && !SameAs<remove_cvref_t<U>, InPlaceT> &&
                 !SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_constructible_v<DynRef<Trait>, U &&>)
    constexpr explicit Optional(InPlaceT, U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>)
        : ref_(loia::forward<U>(u)) {}

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(DynRef<Trait> ref) noexcept {
        ref_ = ref;
        return *this;
    }

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_convertible_v<U &&, DynRef<Trait>>)
    constexpr Optional &operator=(U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>) {
        ref_ = DynRef<Trait>(loia::forward<U>(u));
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return ref_.vtable_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return ref_.vtable_ != nullptr; }

    [[nodiscard]] constexpr DynRef<Trait> *operator->() noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::addressof(ref_);
    }

    [[nodiscard]] constexpr const DynRef<Trait> *operator->() const noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::addressof(ref_);
    }

    [[nodiscard]] constexpr DynRef<Trait> &operator*() & noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return ref_;
    }

    [[nodiscard]] constexpr const DynRef<Trait> &operator*() const & noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return ref_;
    }

    [[nodiscard]] constexpr DynRef<Trait> &&operator*() && noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::move(ref_);
    }

    [[nodiscard]] constexpr const DynRef<Trait> &&operator*() const && noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::move(ref_);
    }

    [[nodiscard]] constexpr DynRef<Trait> &value() & noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return ref_;
    }

    [[nodiscard]] constexpr const DynRef<Trait> &value() const & noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return ref_;
    }

    [[nodiscard]] constexpr DynRef<Trait> &&value() && noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return loia::move(ref_);
    }

    [[nodiscard]] constexpr const DynRef<Trait> &&value() const && noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return loia::move(ref_);
    }

    template <class U>
        requires(is_convertible_v<U &&, DynRef<Trait>>)
    [[nodiscard]] constexpr DynRef<Trait> value_or(U &&default_val) const {
        return has_value() ? ref_ : static_cast<DynRef<Trait>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, DynRef<Trait>>)
    [[nodiscard]] constexpr DynRef<Trait> value_or_else(F &&f) const {
        return has_value() ? ref_ : static_cast<DynRef<Trait>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        reset();
        return out;
    }

    constexpr DynRef<Trait> &emplace(DynRef<Trait> ref) noexcept {
        ref_ = ref;
        return ref_;
    }

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_constructible_v<DynRef<Trait>, U &&>)
    constexpr DynRef<Trait> &emplace(U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>) {
        ref_ = DynRef<Trait>(loia::forward<U>(u));
        return ref_;
    }

    constexpr void reset() noexcept {
        ref_.data_ = nullptr;
        ref_.vtable_ = nullptr;
    }

    constexpr void swap(Optional &other) noexcept { ref_.swap(other.ref_); }

    template <class F>
        requires detail::OptionalAndThenFn<F, DynRef<Trait> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, DynRef<Trait> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), ref_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const DynRef<Trait> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const DynRef<Trait> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), ref_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, DynRef<Trait> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, DynRef<Trait> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(ref_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const DynRef<Trait> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const DynRef<Trait> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(ref_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, DynRef<Trait> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, DynRef<Trait> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), ref_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), ref_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const DynRef<Trait> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const DynRef<Trait> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), ref_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), ref_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, DynRef<Trait> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, DynRef<Trait> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(ref_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(ref_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const DynRef<Trait> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const DynRef<Trait> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(ref_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(ref_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) const & {
        return has_value() ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const DynRef<Trait> &> && ConvertibleTo<invoke_result_t<Pred, const DynRef<Trait> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) const {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), ref_))) {
            return *this;
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, DynRef<Trait> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), ref_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const DynRef<Trait> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), ref_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const DynRef<Trait> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const DynRef<Trait> &>(ref_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const DynRef<Trait> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const DynRef<Trait> &>(ref_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<DynRef<Trait>, decay_t<E>> ok_or(E &&err) const {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<DynRef<Trait>, ErrT>(in_place, ref_);
        return Expected<DynRef<Trait>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) const {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<DynRef<Trait>, ErrT>(in_place, ref_);
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<DynRef<Trait>, ErrT>(unexpect);
        } else {
            return Expected<DynRef<Trait>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : ref_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    DynRef<Trait> ref_{typename DynRef<Trait>::NicheEmptyTag{}};
};

// Non-null, deep-const, move-only 16-byte owning trait object allocated via <loia/alloc.h>.
// Adopts loia::Box<Concrete> with zero reallocation. Moved-from instances are destroy-only.
template <DynTrait Trait>
struct Box<Dyn<Trait>> {
    friend class Optional<Box<Dyn<Trait>>>;

    using element_type = Dyn<Trait>;
    using trait_type = Trait;

    Box() = delete;

    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;

    constexpr Box(Box &&other) noexcept : data_(loia::exchange(other.data_, nullptr)), vtable_(loia::exchange(other.vtable_, nullptr)) {}

    // Zero-reallocation adoption of an owning loia::Box<T>.
    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    constexpr Box(Box<T> &&concrete) noexcept : data_(loia::move(concrete).into_raw()), vtable_(&detail::dyn_box_vtable_v<Trait, T>) {}

    Box &operator=(Box &&other) noexcept {
        if (this != loia::addressof(other)) {
            void *old_data = loia::exchange(data_, loia::exchange(other.data_, nullptr));
            const auto *old_vt = loia::exchange(vtable_, loia::exchange(other.vtable_, nullptr));
            if (old_vt != nullptr) {
                old_vt->destroy(old_data);
            }
        }
        return *this;
    }

    ~Box() noexcept { destroy_owned(); }

    [[nodiscard]] constexpr DynRef<Trait> as_mut() & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return DynRef<Trait>(data_, &vtable_->methods);
    }

    DynRef<Trait> as_mut() && = delete;

    [[nodiscard]] constexpr DynRef<const Trait> as_ref() const & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return DynRef<const Trait>(data_, &vtable_->methods);
    }

    DynRef<const Trait> as_ref() const && = delete;

    [[nodiscard]] constexpr DynRef<Trait> operator*() & noexcept [[clang::lifetimebound]] { return as_mut(); }

    [[nodiscard]] constexpr DynRef<const Trait> operator*() const & noexcept [[clang::lifetimebound]] { return as_ref(); }

    DynRef<Trait> operator*() && = delete;
    DynRef<const Trait> operator*() const && = delete;

    [[nodiscard]] constexpr detail::DynArrowProxy<DynRef<Trait>> operator->() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return {DynRef<Trait>(data_, &vtable_->methods)};
    }

    [[nodiscard]] constexpr detail::DynArrowProxy<DynRef<const Trait>> operator->() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return {DynRef<const Trait>(data_, &vtable_->methods)};
    }

    constexpr void swap(Box &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(vtable_, other.vtable_);
    }

private:
    struct NicheEmptyTag {};

    constexpr explicit Box(NicheEmptyTag) noexcept : data_(nullptr), vtable_(nullptr) {}

    void destroy_owned() noexcept {
        void *old_data = loia::exchange(data_, nullptr);
        const auto *old_vt = loia::exchange(vtable_, nullptr);
        if (old_vt != nullptr) {
            old_vt->destroy(old_data);
        }
    }

    void *data_;
    const detail::DynBoxVTable<Trait> *vtable_;
};

template <class DynT, SingleObjectType T, class... Args>
    requires(detail::is_dyn_v<DynT> && DynImpl<T, typename DynT::trait_type> && is_nothrow_destructible_v<T> &&
             is_constructible_v<T, Args...>)
[[nodiscard]] Box<DynT> make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    return Box<DynT>(loia::make_box<T>(loia::forward<Args>(args)...));
}

// Niche-optimized Optional<Box<Dyn<Trait>>> reusing vtable_ == nullptr (sizeof == 2 * sizeof(void *)).
template <DynTrait Trait>
class Optional<Box<Dyn<Trait>>> {
    template <class U>
    friend class Optional;

public:
    using value_type = Box<Dyn<Trait>>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    Optional(const Optional &) = delete;
    Optional &operator=(const Optional &) = delete;

    constexpr Optional(Optional &&other) noexcept = default;

    constexpr Optional(Box<Dyn<Trait>> &&box) noexcept : box_(loia::move(box)) {}

    constexpr explicit Optional(InPlaceT, Box<Dyn<Trait>> &&box) noexcept : box_(loia::move(box)) {}

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    constexpr Optional(Box<T> &&concrete) noexcept : box_(loia::move(concrete)) {}

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    constexpr Optional(Optional<Box<T>> &&other) noexcept
        : box_(other.has_value() ? Box<Dyn<Trait>>(loia::move(*other)) : Box<Dyn<Trait>>(typename Box<Dyn<Trait>>::NicheEmptyTag{})) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(Box<Dyn<Trait>> &&box) noexcept {
        box_ = loia::move(box);
        return *this;
    }

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    Optional &operator=(Box<T> &&concrete) noexcept {
        box_ = Box<Dyn<Trait>>(loia::move(concrete));
        return *this;
    }

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    Optional &operator=(Optional<Box<T>> &&other) noexcept {
        if (other.has_value()) {
            box_ = Box<Dyn<Trait>>(loia::move(*other));
        } else {
            reset();
        }
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept = default;

    [[nodiscard]] constexpr bool has_value() const noexcept { return box_.vtable_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return box_.vtable_ != nullptr; }

    [[nodiscard]] constexpr Box<Dyn<Trait>> *operator->() & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::addressof(box_);
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> *operator->() const & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::addressof(box_);
    }

    Box<Dyn<Trait>> *operator->() && = delete;
    const Box<Dyn<Trait>> *operator->() const && = delete;

    [[nodiscard]] constexpr Box<Dyn<Trait>> &operator*() & noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &operator*() const & noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr Box<Dyn<Trait>> &&operator*() && noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &&operator*() const && noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr Box<Dyn<Trait>> &value() & noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &value() const & noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr Box<Dyn<Trait>> &&value() && noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &&value() const && noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Box<Dyn<Trait>>>)
    [[nodiscard]] constexpr Box<Dyn<Trait>> value_or(U &&default_val) && {
        return has_value() ? loia::move(box_) : static_cast<Box<Dyn<Trait>>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Box<Dyn<Trait>>>)
    [[nodiscard]] constexpr Box<Dyn<Trait>> value_or_else(F &&f) && {
        return has_value() ? loia::move(box_) : static_cast<Box<Dyn<Trait>>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(loia::move(*this)); }

    Box<Dyn<Trait>> &emplace(Box<Dyn<Trait>> &&box) noexcept {
        box_ = loia::move(box);
        return box_;
    }

    template <SingleObjectType T, class... Args>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T> && is_constructible_v<T, Args...>)
    Box<Dyn<Trait>> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        box_ = loia::make_box<Dyn<Trait>, T>(loia::forward<Args>(args)...);
        return box_;
    }

    void reset() noexcept { box_.destroy_owned(); }

    constexpr void swap(Optional &other) noexcept { box_.swap(other.box_); }

    [[nodiscard]] constexpr Optional<Box<Dyn<Trait>> &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<Box<Dyn<Trait>> &>(box_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const Box<Dyn<Trait>> &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<Dyn<Trait>> &>(box_) : nullopt;
    }

    Optional<Box<Dyn<Trait>> &> as_ref() && = delete;
    Optional<const Box<Dyn<Trait>> &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const Box<Dyn<Trait>> &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<Dyn<Trait>> &>(box_) : nullopt;
    }

    Optional<const Box<Dyn<Trait>> &> as_cref() const && = delete;

    template <class F>
        requires detail::OptionalAndThenFn<F, Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Box<Dyn<Trait>> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<Dyn<Trait>> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Box<Dyn<Trait>> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<Dyn<Trait>> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Box<Dyn<Trait>> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Box<Dyn<Trait>> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Box<Dyn<Trait>> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Box<Dyn<Trait>> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const Box<Dyn<Trait>> &> && ConvertibleTo<invoke_result_t<Pred, const Box<Dyn<Trait>> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) && {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), static_cast<const Box<Dyn<Trait>> &>(box_)))) {
            return loia::move(*this);
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, Box<Dyn<Trait>> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<Dyn<Trait>> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<Dyn<Trait>> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<Dyn<Trait>> &>(box_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const Box<Dyn<Trait>> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<Dyn<Trait>> &>(box_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<Box<Dyn<Trait>>, decay_t<E>> ok_or(E &&err) && {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<Box<Dyn<Trait>>, ErrT>(in_place, loia::move(box_));
        return Expected<Box<Dyn<Trait>>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) && {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<Box<Dyn<Trait>>, ErrT>(in_place, loia::move(box_));
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<Box<Dyn<Trait>>, ErrT>(unexpect);
        } else {
            return Expected<Box<Dyn<Trait>>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : box_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    Box<Dyn<Trait>> box_{typename Box<Dyn<Trait>>::NicheEmptyTag{}};
};

template <class DynT, SingleObjectType T, class... Args>
    requires(detail::is_dyn_v<DynT> && DynImpl<T, typename DynT::trait_type> && is_nothrow_destructible_v<T> &&
             is_constructible_v<T, Args...>)
[[nodiscard]] Optional<Box<DynT>> try_make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    Optional<Box<T>> concrete = loia::try_make_box<T>(loia::forward<Args>(args)...);
    if (!concrete.has_value()) return nullopt;
    return Box<DynT>(loia::move(*concrete));
}

} // namespace loia
