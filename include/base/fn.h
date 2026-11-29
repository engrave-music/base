#pragma once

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
    using is_nullable_callable = void;
    using InvokeFn = R (*)(FnRefStorage, Args &&...) noexcept(IsNoexcept);

    FnRefStorage storage_{};
    InvokeFn invoke_ = nullptr;

    constexpr FnRefBase() noexcept = default;

    constexpr FnRefBase(nullptr_t) noexcept {}

    template <class F>
    static consteval bool valid_target() {
        using Raw = remove_reference_t<F>;
        using Decayed = decay_t<F>;
        if constexpr (is_fn_ref_v<remove_cvref_t<F>> || is_volatile_v<Raw>) {
            return false;
        } else if constexpr (RefWrapper<F>) {
            return valid_target<typename remove_cvref_t<F>::type &>();
        } else if constexpr (is_member_pointer_v<Decayed>) {
            constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, Decayed, Args...> : is_invocable_r_v<R, Decayed, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, Decayed, Args...>();
            }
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
        } else if constexpr (is_member_pointer_v<Decayed>) {
            if (!fn) {
                storage_.obj = nullptr;
                invoke_ = nullptr;
                return;
            }
            storage_.obj = const_cast<void *>(static_cast<const void *>(base::addressof(fn)));
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(*static_cast<const Decayed *>(s.obj), base::forward<Args>(args)...);
            };
        } else if constexpr (is_function_v<Raw>) {
            using FnPtr = Raw *;
            storage_.fn = reinterpret_cast<void (*)()>(&fn);
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(reinterpret_cast<FnPtr>(s.fn), base::forward<Args>(args)...);
            };
        } else if constexpr (is_pointer_v<Decayed> && is_function_v<remove_pointer_t<Decayed>>) {
            if (!fn) {
                storage_.fn = nullptr;
                invoke_ = nullptr;
                return;
            }
            storage_.fn = reinterpret_cast<void (*)()>(fn);
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(reinterpret_cast<Decayed>(s.fn), base::forward<Args>(args)...);
            };
        } else {
            if constexpr (NullableCallable<F>) {
                if (!fn) {
                    storage_.obj = nullptr;
                    invoke_ = nullptr;
                    return;
                }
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
        if constexpr (is_pointer_v<decltype(V)> || is_member_pointer_v<decltype(V)>) {
            if constexpr (V == nullptr) {
                storage_.obj = nullptr;
                invoke_ = nullptr;
                return;
            }
        }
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
        using Target = conditional_t<IsConst, const remove_const_t<T>, T>;
        storage_.obj = const_cast<void *>(static_cast<const void *>(obj));
        invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, static_cast<Target *>(s.obj), base::forward<Args>(args)...);
        };
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return invoke_ != nullptr; }

    constexpr R operator()(Args... args) const noexcept(IsNoexcept) { return invoke_(storage_, base::forward<Args>(args)...); }
};

} // namespace detail

// Non-owning, 16-byte, trivially copyable callable view (C++26 std::function_ref semantics).
template <class Sig>
struct FnRef;

template <class R, class... Args>
struct FnRef<R(Args...)> : detail::FnRefBase<R, false, false, Args...> {
    using Base = detail::FnRefBase<R, false, false, Args...>;
    using Base::Base;
    using Base::operator bool;
    using Base::operator();

    constexpr FnRef() noexcept = default;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    constexpr FnRef &operator=(nullptr_t) noexcept {
        this->storage_.obj = nullptr;
        this->invoke_ = nullptr;
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t>)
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
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }
};

template <class R, class... Args>
struct FnRef<R(Args...) const> : detail::FnRefBase<R, true, false, Args...> {
    using Base = detail::FnRefBase<R, true, false, Args...>;
    using Base::Base;
    using Base::operator bool;
    using Base::operator();

    constexpr FnRef() noexcept = default;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    constexpr FnRef &operator=(nullptr_t) noexcept {
        this->storage_.obj = nullptr;
        this->invoke_ = nullptr;
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t>)
    FnRef &operator=(F &&) = delete;

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }
};

template <class R, class... Args>
struct FnRef<R(Args...) noexcept> : detail::FnRefBase<R, false, true, Args...> {
    using Base = detail::FnRefBase<R, false, true, Args...>;
    using Base::Base;
    using Base::operator bool;
    using Base::operator();

    constexpr FnRef() noexcept = default;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    constexpr FnRef &operator=(nullptr_t) noexcept {
        this->storage_.obj = nullptr;
        this->invoke_ = nullptr;
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t>)
    FnRef &operator=(F &&) = delete;

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }
};

template <class R, class... Args>
struct FnRef<R(Args...) const noexcept> : detail::FnRefBase<R, true, true, Args...> {
    using Base = detail::FnRefBase<R, true, true, Args...>;
    using Base::Base;
    using Base::operator bool;
    using Base::operator();

    constexpr FnRef() noexcept = default;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    constexpr FnRef &operator=(nullptr_t) noexcept {
        this->storage_.obj = nullptr;
        this->invoke_ = nullptr;
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t>)
    FnRef &operator=(F &&) = delete;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(base::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj) noexcept {
        this->template bind_nontype_obj<V>(base::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }
};

} // namespace base
