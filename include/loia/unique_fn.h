#pragma once

#include "loia/alloc.h"
#include "loia/fn.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

namespace detail {

// Rejects reference_wrapper<UniqueFn<SameSig>> (and const) via a structural .get() check
// to avoid libc++ reference_wrapper converting-constructor constraint recursion without <functional>.
template <class T, class Self>
concept SelfRefWrapper = requires(const T &w) {
    typename T::type;
    requires is_same_v<remove_cv_t<typename T::type>, Self>;
    requires is_same_v<decltype(w.get()), typename T::type &>;
};

template <class R, bool IsConst, bool IsOnce, bool IsNoexcept, usize InlineBytes, class... Args>
struct UniqueFnBase {
    using is_nullable_callable = void;
    static constexpr usize k_inline_bytes = InlineBytes;

    UniqueFnBase() noexcept = default;

    UniqueFnBase(nullptr_t) noexcept {}

    UniqueFnBase(UniqueFnBase &&other) noexcept {
        if (const Ops *ops = loia::exchange(other.ops_, nullptr)) {
            ops->relocate(buf_, other.buf_);
            ops_ = ops;
        }
    }

    UniqueFnBase(const UniqueFnBase &) = delete;
    UniqueFnBase &operator=(const UniqueFnBase &) = delete;

    ~UniqueFnBase() {
        // A target destructor can install another target while the wrapper is being destroyed.
        while (ops_) {
            reset();
        }
    }

    UniqueFnBase &operator=(UniqueFnBase &&other) noexcept {
        if (this != loia::addressof(other)) {
            const Ops *old_ops = loia::exchange(ops_, nullptr);
            alignas(k_sbo_align) u8 old_buf[k_sbo_size];
            if (old_ops && old_ops->destroy) {
                old_ops->relocate(old_buf, buf_);
            }
            if (const Ops *new_ops = loia::exchange(other.ops_, nullptr)) {
                new_ops->relocate(buf_, other.buf_);
                ops_ = new_ops;
            }
            if (old_ops && old_ops->destroy) {
                old_ops->destroy(old_buf);
            }
        }
        return *this;
    }

    template <class F>
    static consteval bool valid_target() {
        using Decayed = decay_t<F>;
        if constexpr (is_fn_ref_v<Decayed> || !is_constructible_v<Decayed, F> || !is_nothrow_destructible_v<Decayed>) {
            return false;
        } else {
            using TargetRef = conditional_t<IsOnce, Decayed &&, conditional_t<IsConst, const Decayed &, Decayed &>>;
            constexpr bool invocable =
                IsNoexcept ? is_nothrow_invocable_r_v<R, TargetRef, Args...> : is_invocable_r_v<R, TargetRef, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, TargetRef, Args...>();
            }
        }
    }

    void reset() noexcept {
        if (const Ops *ops = loia::exchange(ops_, nullptr)) {
            if (ops->destroy) {
                alignas(k_sbo_align) u8 old_buf[k_sbo_size];
                ops->relocate(old_buf, buf_);
                ops->destroy(old_buf);
            }
        }
    }

    void swap(UniqueFnBase &other) noexcept {
        if (this == loia::addressof(other)) return;
        if (!ops_ && !other.ops_) return;
        if (!ops_) {
            const Ops *b_ops = loia::exchange(other.ops_, nullptr);
            b_ops->relocate(buf_, other.buf_);
            ops_ = b_ops;
            return;
        }
        if (!other.ops_) {
            other.swap(*this);
            return;
        }
        alignas(k_sbo_align) u8 tmp[k_sbo_size];
        const Ops *a_ops = ops_;
        const Ops *b_ops = other.ops_;
        a_ops->relocate(tmp, buf_);
        b_ops->relocate(buf_, other.buf_);
        a_ops->relocate(other.buf_, tmp);
        ops_ = b_ops;
        other.ops_ = a_ops;
    }

    [[nodiscard]] explicit operator bool() const noexcept { return ops_ != nullptr; }

    [[nodiscard]] bool is_inline() const noexcept { return ops_ != nullptr && ops_->relocate != &relocate_heap; }

    friend bool operator==(const UniqueFnBase &fn, nullptr_t) noexcept { return fn.ops_ == nullptr; }

    friend bool operator==(nullptr_t, const UniqueFnBase &fn) noexcept { return fn.ops_ == nullptr; }

    friend bool operator!=(const UniqueFnBase &fn, nullptr_t) noexcept { return fn.ops_ != nullptr; }

    friend bool operator!=(nullptr_t, const UniqueFnBase &fn) noexcept { return fn.ops_ != nullptr; }

private:
    static constexpr usize k_sbo_size = InlineBytes;
    static constexpr usize k_sbo_align = alignof(void *);
    using InvokeByte = conditional_t<IsConst, const u8, u8>;

    struct Ops {
        R (*invoke)(InvokeByte *, Args &&...) noexcept(IsNoexcept);
        void (*relocate)(void *dst, void *src) noexcept;
        void (*destroy)(u8 *) noexcept;
    };

    // Any nothrow-move-constructible target fitting within the inline buffer lives in SBO
    // (including move-only lambdas capturing Box, String, or Vec), relocated via typed move+destroy
    // Inline storage avoids heap allocation for callables with nothrow move; trivially copyable
    // targets relocate via mem_copy, while non-trivial targets use typed move + destroy.
    template <class T>
    static constexpr bool fits_inline = sizeof(T) <= k_sbo_size && alignof(T) <= k_sbo_align && is_nothrow_move_constructible_v<T>;

    template <class T, class Byte>
    static auto *target(Byte *buf) noexcept {
        using Target = conditional_t<is_const_v<Byte>, const T, T>;
        if constexpr (fits_inline<T>) {
            return __builtin_launder(reinterpret_cast<Target *>(buf));
        } else {
            void *ptr = nullptr;
            loia::mem_copy(&ptr, buf, sizeof(ptr));
            return static_cast<Target *>(ptr);
        }
    }

    template <class T>
    static void relocate_inline(void *dst, void *src) noexcept {
        if constexpr (is_trivially_copyable_v<T>) {
            loia::mem_copy(dst, src, sizeof(T));
        } else {
            T *src_obj = __builtin_launder(static_cast<T *>(src));
            loia::construct_at(static_cast<T *>(dst), loia::move(*src_obj));
            loia::destroy_at(src_obj);
        }
    }

    static void relocate_heap(void *dst, void *src) noexcept { loia::mem_copy(dst, src, sizeof(void *)); }

    template <class T>
    static void destroy_inline(u8 *buf) noexcept {
        loia::destroy_at(__builtin_launder(reinterpret_cast<T *>(buf)));
    }

    template <class T>
    static void destroy_heap(u8 *buf) noexcept {
        void *ptr = nullptr;
        loia::mem_copy(&ptr, buf, sizeof(ptr));
        auto *obj = static_cast<T *>(ptr);
        loia::destroy_at(obj);
        loia::free_bytes(obj, sizeof(T), alignof(T));
    }

    template <class T>
    static constexpr Ops target_ops{
        [](InvokeByte *buf, Args &&...args) noexcept(IsNoexcept) -> R {
            if constexpr (IsOnce) {
                return detail::invoke_r_or_void<R>(loia::move(*target<T>(buf)), loia::forward<Args>(args)...);
            } else {
                return detail::invoke_r_or_void<R>(*target<T>(buf), loia::forward<Args>(args)...);
            }
        },
        fits_inline<T> ? &relocate_inline<T> : &relocate_heap,
        fits_inline<T> ? (is_trivially_destructible_v<T> ? nullptr : &destroy_inline<T>) : &destroy_heap<T>,
    };

protected:
    alignas(k_sbo_align) u8 buf_[k_sbo_size];
    const Ops *ops_ = nullptr;

    template <class F>
    void emplace(F &&fn) {
        if constexpr (NullableCallable<F>) {
            if (!fn) {
                return;
            }
        }

        using Decayed = decay_t<F>;
        if constexpr (fits_inline<Decayed>) {
            loia::construct_at(reinterpret_cast<Decayed *>(buf_), loia::forward<F>(fn));
        } else {
            void *mem = loia::alloc_bytes(sizeof(Decayed), alignof(Decayed));
            if (!mem) loia::oom_abort();
            auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(Decayed), alignof(Decayed)); });
            void *ptr = loia::construct_at(static_cast<Decayed *>(mem), loia::forward<F>(fn));
            guard.dismiss();
            loia::mem_copy(buf_, &ptr, sizeof(ptr));
        }
        ops_ = &target_ops<Decayed>;
    }

    template <class F>
    void assign(F &&fn) {
        UniqueFnBase tmp;
        tmp.emplace(loia::forward<F>(fn));
        *this = loia::move(tmp);
    }
};

} // namespace detail

// Owning move-only callable with configurable inline SBO (default 24 B inline + 8 B ops = 32 B).
// Supports mutable, const, call-once (&&), and noexcept signatures.
// Empty function pointers, member pointers, and nullable wrappers yield an empty UniqueFn.
template <class Sig, usize InlineBytes = 3 * sizeof(void *)>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn;

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...), InlineBytes> : detail::UniqueFnBase<R, false, false, false, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, false, false, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) const, InlineBytes> : detail::UniqueFnBase<R, true, false, false, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, true, false, false, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) const {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) noexcept, InlineBytes> : detail::UniqueFnBase<R, false, false, true, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, false, true, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) noexcept {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) const noexcept, InlineBytes> : detail::UniqueFnBase<R, true, false, true, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, true, false, true, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) const noexcept {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

// Consuming call-once signatures destroy the target before returning, so reference
// return types are rejected to prevent dangling references to captured members.
template <class R, class... Args, usize InlineBytes>
    requires(!is_reference_v<R> && InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) &&, InlineBytes> : detail::UniqueFnBase<R, false, true, false, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, true, false, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) && {
        detail::debug_assert(this->ops_ != nullptr);
        UniqueFn self(loia::move(*this));
        return self.ops_->invoke(self.buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(!is_reference_v<R> && InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) && noexcept, InlineBytes> : detail::UniqueFnBase<R, false, true, true, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, true, true, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) && noexcept {
        detail::debug_assert(this->ops_ != nullptr);
        UniqueFn self(loia::move(*this));
        return self.ops_->invoke(self.buf_, loia::forward<Args>(args)...);
    }
};

template <class Sig, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
inline void swap(UniqueFn<Sig, InlineBytes> &lhs, UniqueFn<Sig, InlineBytes> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class Sig, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct IsTriviallyRelocatable<UniqueFn<Sig, InlineBytes>> : false_type {};

} // namespace loia
