#pragma once

#include "base/optional.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

template <auto V>
struct NontypeT {
    explicit constexpr NontypeT() = default;
};

template <auto V>
inline constexpr NontypeT<V> nontype{};

template <class Sig>
struct FnRef;

namespace detail {

template <class T>
inline constexpr bool is_fn_ref_v = false;

template <class S>
inline constexpr bool is_fn_ref_v<FnRef<S>> = true;

template <class T>
inline constexpr bool is_nontype_v = false;

template <auto V>
inline constexpr bool is_nontype_v<NontypeT<V>> = true;

template <class F>
inline constexpr bool is_non_borrowing_fn_ref_target_v =
    is_fn_ref_v<remove_cvref_t<F>> || RefWrapper<F> || is_function_v<remove_reference_t<F>> ||
    (is_pointer_v<decay_t<F>> && is_function_v<remove_pointer_t<decay_t<F>>>);

template <class R, class Sig>
inline constexpr bool is_safe_fn_ref_fallback_v =
    is_convertible_v<R, FnRef<Sig>> && (is_fn_ref_v<remove_cvref_t<R>> || is_lvalue_reference_v<R> ||
                                        (is_pointer_v<remove_cvref_t<R>> && is_function_v<remove_pointer_t<remove_cvref_t<R>>>) );

template <class F>
concept NullableCallable = is_pointer_v<remove_cvref_t<F>> || is_member_pointer_v<remove_cvref_t<F>> ||
                           requires { typename remove_cvref_t<F>::is_nullable_callable; };

template <class R, class F, class... Args>
consteval bool valid_callable_return() {
    if constexpr (is_void_v<R>) {
        return true;
    } else {
        using Result = invoke_result_t<F, Args...>;
        return !reference_converts_from_temporary_v<R, Result>;
    }
}

union FnRefStorage {
    void *obj = nullptr;
    void (*fn)();
};

template <class R, class F, class... Args>
constexpr R invoke_r_or_void(F &&fn, Args &&...args) {
    if constexpr (is_void_v<R>) {
        base::invoke(base::forward<F>(fn), base::forward<Args>(args)...);
    } else {
        return base::invoke(base::forward<F>(fn), base::forward<Args>(args)...);
    }
}

template <class R, bool IsConst, bool IsNoexcept, class... Args>
struct FnRefBase {
    template <class S>
    friend struct base::FnRef;
    template <class U>
    friend class base::Optional;

    using InvokeFn = R (*)(FnRefStorage, Args &&...) noexcept(IsNoexcept);

    constexpr R operator()(Args... args) const noexcept(IsNoexcept) {
        base::detail::debug_assert(invoke_ != nullptr);
        return invoke_(storage_, base::forward<Args>(args)...);
    }

    constexpr void swap(FnRefBase &other) noexcept {
        base::swap(storage_, other.storage_);
        base::swap(invoke_, other.invoke_);
    }

protected:
    struct NicheEmptyTag {};

    FnRefStorage storage_{};
    InvokeFn invoke_ = nullptr;

    constexpr FnRefBase() noexcept = default;

    constexpr explicit FnRefBase(NicheEmptyTag) noexcept : storage_{}, invoke_(nullptr) {}

    template <class F>
    static consteval bool valid_target() {
        using Raw = remove_reference_t<F>;
        using Decayed = decay_t<F>;
        if constexpr (is_fn_ref_v<remove_cvref_t<F>> || is_volatile_v<Raw> || is_member_pointer_v<Decayed>) {
            return false;
        } else if constexpr (RefWrapper<F>) {
            return valid_target<typename remove_cvref_t<F>::type &>();
        } else if constexpr (is_function_v<Raw> || (is_pointer_v<Decayed> && is_function_v<remove_pointer_t<Decayed>>) ) {
            constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, Decayed, Args...> : is_invocable_r_v<R, Decayed, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, Decayed, Args...>();
            }
        } else {
            using Target = conditional_t<IsConst, const remove_const_t<Raw>, Raw>;
            constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, Target &, Args...> : is_invocable_r_v<R, Target &, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, Target &, Args...>();
            }
        }
    }

    template <auto V>
    static consteval bool valid_nontype_unbound() {
        using F = decltype(V);
        if constexpr (is_pointer_v<F> || is_member_pointer_v<F>) {
            if constexpr (V == nullptr) {
                return false;
            }
        }
        constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, F, Args...> : is_invocable_r_v<R, F, Args...>;
        if constexpr (!invocable) {
            return false;
        } else {
            return valid_callable_return<R, F, Args...>();
        }
    }

    template <auto V, class T>
    static consteval bool valid_nontype_bound() {
        using F = decltype(V);
        using Raw = remove_reference_t<T>;
        if constexpr (is_pointer_v<F> || is_member_pointer_v<F>) {
            if constexpr (V == nullptr) {
                return false;
            }
        }
        if constexpr (is_volatile_v<Raw>) {
            return false;
        } else {
            using Target = conditional_t<IsConst, const remove_const_t<Raw>, Raw>;
            constexpr bool invocable =
                IsNoexcept ? is_nothrow_invocable_r_v<R, F, Target &, Args...> : is_invocable_r_v<R, F, Target &, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, F, Target &, Args...>();
            }
        }
    }

    template <auto V, class T>
    static consteval bool valid_nontype_bound_ptr() {
        using F = decltype(V);
        if constexpr (is_pointer_v<F> || is_member_pointer_v<F>) {
            if constexpr (V == nullptr) {
                return false;
            }
        }
        if constexpr (is_volatile_v<T>) {
            return false;
        } else {
            using Target = conditional_t<IsConst, const remove_const_t<T>, T>;
            constexpr bool invocable =
                IsNoexcept ? is_nothrow_invocable_r_v<R, F, Target *, Args...> : is_invocable_r_v<R, F, Target *, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, F, Target *, Args...>();
            }
        }
    }

    template <class F>
    void bind(F &&fn) noexcept {
        using Raw = remove_reference_t<F>;
        using Decayed = decay_t<F>;

        if constexpr (RefWrapper<F>) {
            bind(fn.get());
        } else if constexpr (is_function_v<Raw>) {
            using FnPtr = Raw *;
            storage_.fn = reinterpret_cast<void (*)()>(&fn);
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(reinterpret_cast<FnPtr>(s.fn), base::forward<Args>(args)...);
            };
        } else if constexpr (is_pointer_v<Decayed> && is_function_v<remove_pointer_t<Decayed>>) {
            detail::debug_assert(fn != nullptr);
            storage_.fn = reinterpret_cast<void (*)()>(fn);
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(reinterpret_cast<Decayed>(s.fn), base::forward<Args>(args)...);
            };
        } else {
            if constexpr (NullableCallable<F>) {
                detail::debug_assert(static_cast<bool>(fn));
            }
            using Target = conditional_t<IsConst, const remove_const_t<Raw>, Raw>;
            storage_.obj = const_cast<void *>(static_cast<const void *>(base::addressof(fn)));
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(*static_cast<Target *>(s.obj), base::forward<Args>(args)...);
            };
        }
    }

    template <auto V>
    constexpr void bind_nontype() noexcept {
        storage_.obj = nullptr;
        invoke_ = [](FnRefStorage, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, base::forward<Args>(args)...);
        };
    }

    template <auto V, class T>
    void bind_nontype_obj(T &&obj) noexcept {
        using Target = conditional_t<IsConst, const remove_const_t<remove_reference_t<T>>, remove_reference_t<T>>;
        storage_.obj = const_cast<void *>(static_cast<const void *>(base::addressof(obj)));
        invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, *static_cast<Target *>(s.obj), base::forward<Args>(args)...);
        };
    }

    template <auto V, class T>
    void bind_nontype_ptr(T *obj) noexcept {
        if constexpr (is_member_pointer_v<decltype(V)>) {
            detail::debug_assert(obj != nullptr);
        }
        using Target = conditional_t<IsConst, const remove_const_t<T>, T>;
        storage_.obj = const_cast<void *>(static_cast<const void *>(obj));
        invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, static_cast<Target *>(s.obj), base::forward<Args>(args)...);
        };
    }
};

} // namespace detail

// Non-null, non-owning, 16-byte, trivially copyable callable view (C++26 std::function_ref semantics).
template <class Sig>
struct FnRef;

template <class R, class... Args>
struct FnRef<R(Args...)> : detail::FnRefBase<R, false, false, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, false, false, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    // Direct rebind from stricter-qualified FnRef specializations without wrapping.
    constexpr FnRef(const FnRef<R(Args...) const> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    constexpr FnRef(const FnRef<R(Args...) noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class R, class... Args>
struct FnRef<R(Args...) const> : detail::FnRefBase<R, true, false, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, true, false, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class R, class... Args>
struct FnRef<R(Args...) noexcept> : detail::FnRefBase<R, false, true, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, false, true, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class R, class... Args>
struct FnRef<R(Args...) const noexcept> : detail::FnRefBase<R, true, true, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, true, true, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class Sig>
constexpr void swap(FnRef<Sig> &lhs, FnRef<Sig> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class Sig>
struct IsTriviallyRelocatable<FnRef<Sig>> : true_type {};

// Niche-optimized Optional<FnRef<Sig>> reusing invoke_ == nullptr (sizeof == 2 * sizeof(void *)).
template <class Sig>
class Optional<FnRef<Sig>> {
    template <class U>
    friend class Optional;

public:
    using value_type = FnRef<Sig>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() = default;

    constexpr Optional(FnRef<Sig> fn) noexcept : fn_(fn) {}

    template <class OtherSig>
        requires(!SameAs<OtherSig, Sig> && is_convertible_v<FnRef<OtherSig>, FnRef<Sig>>)
    constexpr Optional(const Optional<FnRef<OtherSig>> &other) noexcept : fn_(typename FnRef<Sig>::NicheEmptyTag{}) {
        if (other.has_value()) {
            fn_ = FnRef<Sig>(*other);
        }
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, Optional> && !detail::is_optional_v<remove_cvref_t<F>> &&
                 !SameAs<remove_cvref_t<F>, NullOptT> && !SameAs<remove_cvref_t<F>, nullptr_t> && !SameAs<remove_cvref_t<F>, InPlaceT> &&
                 !detail::is_nontype_v<remove_cvref_t<F>> && !SameAs<remove_cvref_t<F>, FnRef<Sig>> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && is_constructible_v<FnRef<Sig>, F>)
    constexpr Optional(F &&fn) noexcept : fn_(base::forward<F>(fn)) {}

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, Optional> && !detail::is_optional_v<remove_cvref_t<F>> &&
                 !SameAs<remove_cvref_t<F>, NullOptT> && !SameAs<remove_cvref_t<F>, nullptr_t> && !SameAs<remove_cvref_t<F>, InPlaceT> &&
                 !detail::is_nontype_v<remove_cvref_t<F>> && !SameAs<remove_cvref_t<F>, FnRef<Sig>> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && is_constructible_v<FnRef<Sig>, F>)
    Optional(F &&fn [[clang::lifetimebound]]) noexcept : fn_(base::forward<F>(fn)) {}

    template <auto V>
        requires(is_constructible_v<FnRef<Sig>, NontypeT<V>>)
    constexpr Optional(NontypeT<V> tag) noexcept : fn_(tag) {}

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && is_constructible_v<FnRef<Sig>, NontypeT<V>, T>)
    Optional(NontypeT<V> tag, T &&obj [[clang::lifetimebound]]) noexcept : fn_(tag, base::forward<T>(obj)) {}

    template <auto V, class T>
        requires(is_constructible_v<FnRef<Sig>, NontypeT<V>, T *>)
    Optional(NontypeT<V> tag, T *obj) noexcept : fn_(tag, obj) {}

    template <class... Args>
        requires(is_constructible_v<FnRef<Sig>, Args...>)
    constexpr explicit Optional(InPlaceT, Args &&...args) noexcept : fn_(base::forward<Args>(args)...) {}

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(FnRef<Sig> fn) noexcept {
        fn_ = fn;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return fn_.invoke_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return fn_.invoke_ != nullptr; }

    [[nodiscard]] constexpr FnRef<Sig> *operator->() noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return base::addressof(fn_);
    }

    [[nodiscard]] constexpr const FnRef<Sig> *operator->() const noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return base::addressof(fn_);
    }

    [[nodiscard]] constexpr FnRef<Sig> &operator*() & noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return fn_;
    }

    [[nodiscard]] constexpr const FnRef<Sig> &operator*() const & noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return fn_;
    }

    [[nodiscard]] constexpr FnRef<Sig> &&operator*() && noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return base::move(fn_);
    }

    [[nodiscard]] constexpr const FnRef<Sig> &&operator*() const && noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return base::move(fn_);
    }

    [[nodiscard]] constexpr FnRef<Sig> &value() & noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return fn_;
    }

    [[nodiscard]] constexpr const FnRef<Sig> &value() const & noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return fn_;
    }

    [[nodiscard]] constexpr FnRef<Sig> &&value() && noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return base::move(fn_);
    }

    [[nodiscard]] constexpr const FnRef<Sig> &&value() const && noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return base::move(fn_);
    }

    template <class U>
        requires(detail::is_safe_fn_ref_fallback_v<U &&, Sig>)
    [[nodiscard]] constexpr FnRef<Sig> value_or(U &&default_val) const {
        return has_value() ? fn_ : static_cast<FnRef<Sig>>(base::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && detail::is_safe_fn_ref_fallback_v<invoke_result_t<F>, Sig>)
    [[nodiscard]] constexpr FnRef<Sig> value_or_else(F &&f) const {
        return has_value() ? fn_ : static_cast<FnRef<Sig>>(base::invoke(base::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        reset();
        return out;
    }

    template <class... Args>
        requires(is_constructible_v<FnRef<Sig>, Args...>)
    constexpr FnRef<Sig> &emplace(Args &&...args) noexcept {
        fn_ = FnRef<Sig>(base::forward<Args>(args)...);
        return fn_;
    }

    constexpr void reset() noexcept {
        fn_.storage_.obj = nullptr;
        fn_.invoke_ = nullptr;
    }

    constexpr void swap(Optional &other) noexcept { fn_.swap(other.fn_); }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, FnRef<Sig> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), fn_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const FnRef<Sig> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), fn_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, FnRef<Sig> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), base::move(fn_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const FnRef<Sig> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), base::move(fn_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, FnRef<Sig> &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), fn_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const FnRef<Sig> &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), fn_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, FnRef<Sig> &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), base::move(fn_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const FnRef<Sig> &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), base::move(fn_));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) const & {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? *this : base::invoke(base::forward<F>(f));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? base::move(*this) : base::invoke(base::forward<F>(f));
    }

private:
    template <class F, class Arg>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Arg &&arg)
        : fn_(base::invoke(base::forward<F>(f), base::forward<Arg>(arg))) {}

    FnRef<Sig> fn_{typename FnRef<Sig>::NicheEmptyTag{}};
};

template <class Sig>
struct IsTriviallyRelocatable<Optional<FnRef<Sig>>> : true_type {};

} // namespace base
