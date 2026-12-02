#pragma once

#include "base/alloc.h"
#include "base/optional.h"
#include "base/span.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

template <class T, usize N>
struct SmallVec {
    static_assert(N > 0, "SmallVec inline capacity N must be > 0; use Vec<T> for dynamic-only storage");

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    static constexpr usize inline_capacity = N;

    constexpr SmallVec() noexcept = default;

    explicit SmallVec(usize count)
        requires(is_default_constructible_v<T>)
    {
        activate_inline_storage();
        if (count == 0) return;
        if (count > N) reserve_exact(count);
        auto free_guard = base::make_defer([this]() noexcept {
            if (is_heap()) {
                base::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
                cap_ = N;
                activate_inline_storage();
            }
        });
        default_construct_range(raw_data(), count);
        size_ = count;
        free_guard.dismiss();
    }

    SmallVec(const T *first, const T *last)
        requires(is_copy_constructible_v<T>)
    {
        activate_inline_storage();
        detail::debug_assert(first <= last);
        const usize n = static_cast<usize>(last - first);
        if (n == 0) return;
        if (n > N) reserve_exact(n);
        auto free_guard = base::make_defer([this]() noexcept {
            if (is_heap()) {
                base::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
                cap_ = N;
                activate_inline_storage();
            }
        });
        copy_construct_range(raw_data(), first, n);
        size_ = n;
        free_guard.dismiss();
    }

    explicit SmallVec(Span<const T> s)
        requires(is_copy_constructible_v<T>)
        : SmallVec(s.data(), s.data() + s.size()) {}

    SmallVec(const SmallVec &other)
        requires(is_copy_constructible_v<T>)
    {
        activate_inline_storage();
        if (other.size_ == 0) return;
        if (other.size_ > N) reserve_exact(other.size_);
        auto free_guard = base::make_defer([this]() noexcept {
            if (is_heap()) {
                base::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
                cap_ = N;
                activate_inline_storage();
            }
        });
        copy_construct_range(raw_data(), other.data(), other.size_);
        size_ = other.size_;
        free_guard.dismiss();
    }

    SmallVec &operator=(const SmallVec &other)
        requires(is_copy_constructible_v<T>)
    {
        if (this == &other) return *this;
        assign(other.as_span());
        return *this;
    }

    SmallVec(SmallVec &&other) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (other.is_heap()) {
            storage_.heap_ptr = other.storage_.heap_ptr;
            size_ = other.size_;
            cap_ = other.cap_;
            other.size_ = 0;
            other.cap_ = N;
            other.activate_inline_storage();
        } else {
            activate_inline_storage();
            if (other.size_ > 0) {
                relocate_from_live(other.inline_data(), other.size_, inline_data_raw());
                size_ = other.size_;
                other.size_ = 0;
            }
        }
    }

    SmallVec &operator=(SmallVec &&other) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (this == base::addressof(other)) return *this;
        if (other.is_heap()) {
            // Detach incoming heap storage before destroying old storage: other may live inside *this.
            T *new_ptr = other.storage_.heap_ptr;
            const usize new_size = other.size_;
            const usize new_cap = other.cap_;
            other.size_ = 0;
            other.cap_ = N;
            other.activate_inline_storage();
            if (size_ > 0) {
                base::destroy_n(data(), size_);
                size_ = 0;
            }
            if (is_heap()) {
                base::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
            }
            storage_.heap_ptr = new_ptr;
            size_ = new_size;
            cap_ = new_cap;
            return *this;
        }
        if (is_heap()) {
            // *this is heap and other is inline; other may live inside *this's heap buffer.
            // Relocate other into our unused inline storage before destroying the old heap buffer.
            T *old_ptr = storage_.heap_ptr;
            const usize old_size = size_;
            const usize old_cap = cap_;
            const usize new_size = other.size_;
            auto restore_heap = base::make_defer([this, old_ptr]() noexcept { storage_.heap_ptr = old_ptr; });
            activate_inline_storage();
            if (new_size > 0) {
                relocate_from_live(other.inline_data(), new_size, inline_data_raw());
                other.size_ = 0;
            }
            restore_heap.dismiss();
            size_ = new_size;
            cap_ = N;
            if (old_size > 0) {
                base::destroy_n(old_ptr, old_size);
            }
            base::free_bytes(old_ptr, old_cap * sizeof(T), alignof(T));
            return *this;
        }
        if (size_ == 0) {
            if (other.size_ > 0) {
                activate_inline_storage();
                relocate_from_live(other.inline_data(), other.size_, inline_data_raw());
                size_ = other.size_;
                other.size_ = 0;
            }
            return *this;
        }
        if (other.size_ == 0) {
            base::destroy_n(inline_data(), size_);
            size_ = 0;
            return *this;
        }
        // Both inline and non-empty: destroying *this's elements may destroy other via owned storage.
        SmallVec tmp(base::move(other));
        base::destroy_n(inline_data(), size_);
        size_ = 0;
        relocate_from_live(tmp.inline_data(), tmp.size_, inline_data_raw());
        size_ = tmp.size_;
        tmp.size_ = 0;
        return *this;
    }

    constexpr ~SmallVec() noexcept {
        if (size_ > 0 || is_heap()) {
            destroy_nonempty();
        }
    }

    [[nodiscard]] static SmallVec with_capacity(usize cap) {
        SmallVec v;
        if (cap > N) v.reserve_exact(cap);
        return v;
    }

    [[nodiscard]] static SmallVec filled(usize count, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        SmallVec v;
        if (count == 0) return v;
        v.activate_inline_storage();
        if (count > N) v.reserve_exact(count);
        auto free_guard = base::make_defer([&v]() noexcept {
            if (v.is_heap()) {
                base::free_bytes(v.storage_.heap_ptr, v.cap_ * sizeof(T), alignof(T));
                v.cap_ = N;
                v.activate_inline_storage();
            }
        });
        fill_construct_range(v.raw_data(), count, val);
        v.size_ = count;
        free_guard.dismiss();
        return v;
    }

    [[nodiscard]] static SmallVec from_span(Span<const T> s)
        requires(is_copy_constructible_v<T>)
    {
        return SmallVec(s);
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&> && ...)
    [[nodiscard]] static SmallVec of(Args &&...args) {
        SmallVec v;
        if constexpr (sizeof...(Args) > 0) {
            if constexpr (sizeof...(Args) > N) {
                v.reserve_exact(sizeof...(Args));
            }
            (v.emplace_back_unchecked(base::forward<Args>(args)), ...);
        }
        return v;
    }

    [[nodiscard]] static constexpr usize max_size() noexcept { return static_cast<usize>(-1) / sizeof(T); }

    [[nodiscard]] constexpr bool is_heap() const noexcept { return cap_ > N; }

    [[nodiscard]] T *data() noexcept [[clang::lifetimebound]] { return is_heap() ? storage_.heap_ptr : inline_data(); }

    [[nodiscard]] const T *data() const noexcept [[clang::lifetimebound]] { return is_heap() ? storage_.heap_ptr : inline_data(); }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] T *begin() noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] const T *begin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] T *end() noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] const T *end() const noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] const T *cbegin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] const T *cend() const noexcept [[clang::lifetimebound]] { return data() + size_; }

    [[nodiscard]] Span<T> as_span() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    [[nodiscard]] Span<const T> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    [[nodiscard]] Span<T> span() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    [[nodiscard]] Span<const T> span() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    operator Span<T>() noexcept [[clang::lifetimebound]] { return Span<T>(data(), size_); }

    operator Span<const T>() const noexcept [[clang::lifetimebound]] { return Span<const T>(data(), size_); }

    [[nodiscard]] T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data()[i];
    }

    [[nodiscard]] const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data()[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data()[i];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data()[i];
    }

    [[nodiscard]] T &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[0];
    }

    [[nodiscard]] const T &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[0];
    }

    [[nodiscard]] T &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[size_ - 1];
    }

    [[nodiscard]] const T &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data()[size_ - 1];
    }

    [[nodiscard]] bool try_reserve_exact(usize new_cap) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (new_cap <= cap_) return true;
        if (new_cap > max_size()) return false;
        return reallocate_to(new_cap);
    }

    [[nodiscard]] bool try_reserve(usize min_cap) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (min_cap <= cap_) return true;
        const usize new_cap = grow_capacity(min_cap);
        if (new_cap == 0) return false;
        return reallocate_to(new_cap);
    }

    void reserve_exact(usize new_cap) {
        if (!try_reserve_exact(new_cap)) base::oom_abort();
    }

    void reserve(usize min_cap) {
        if (!try_reserve(min_cap)) base::oom_abort();
    }

    void shrink_to_fit() noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (!is_heap()) return;
        if (size_ <= N) {
            T *old_ptr = storage_.heap_ptr;
            const usize old_cap = cap_;
            activate_inline_storage();
            if constexpr (TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
                if (size_ > 0) {
                    base::relocate_n(old_ptr, size_, inline_data_raw());
                }
            } else {
                usize moved = 0;
                auto guard = base::make_defer([this, old_ptr, &moved]() noexcept {
                    base::destroy_n(inline_data_raw(), moved);
                    storage_.heap_ptr = old_ptr;
                });
                for (; moved < size_; ++moved) {
                    base::construct_at(inline_slot_raw(moved), base::move(old_ptr[moved]));
                }
                guard.dismiss();
                base::destroy_n(old_ptr, size_);
            }
            base::free_bytes(old_ptr, old_cap * sizeof(T), alignof(T));
            cap_ = N;
            return;
        }
        if (size_ < cap_) {
            base::ignore = reallocate_to(size_);
        }
    }

    void clear() noexcept {
        if (size_ > 0) {
            base::destroy_n(data(), size_);
            size_ = 0;
        }
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_back(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            return emplace_back_unchecked(base::forward<Args>(args)...);
        }
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        if constexpr (can_use_realloc_for_args<Args...>()) {
            if (is_heap() && !any_arg_aliases_buffer(args...)) {
                if (!reallocate_to(new_cap)) return nullptr;
                return emplace_back_unchecked(base::forward<Args>(args)...);
            }
        }
        void *mem = base::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        usize moved = 0;
        bool slot_constructed = false;
        auto guard = base::make_defer([new_data, new_cap, &moved, &slot_constructed, old_size = size_]() noexcept {
            base::destroy_n(new_data, moved);
            if (slot_constructed) base::destroy_at(new_data + old_size);
            base::free_bytes(new_data, new_cap * sizeof(T), alignof(T));
        });
        T *slot = base::construct_at(new_data + size_, base::forward<Args>(args)...);
        slot_constructed = true;
        const bool was_heap = is_heap();
        T *old_data = data();
        if constexpr (TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
            if (size_ > 0) {
                base::relocate_n(old_data, size_, new_data);
            }
            guard.dismiss();
        } else {
            for (; moved < size_; ++moved) {
                base::construct_at(new_data + moved, base::move(old_data[moved]));
            }
            guard.dismiss();
            base::destroy_n(old_data, size_);
        }
        if (was_heap) {
            base::free_bytes(old_data, cap_ * sizeof(T), alignof(T));
        }
        storage_.heap_ptr = new_data;
        cap_ = new_cap;
        ++size_;
        return slot;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    T &emplace_back(Args &&...args) [[clang::lifetimebound]] {
        T *p = try_emplace_back(base::forward<Args>(args)...);
        if (!p) base::oom_abort();
        return *p;
    }

    [[nodiscard]] T *try_push_back(const T &val)
        [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return try_emplace_back(val); }

    [[nodiscard]] T *try_push_back(T &&val)
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return try_emplace_back(base::move(val)); }

    void push_back(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_push_back(val)) base::oom_abort();
    }

    void push_back(T &&val)
        requires(is_move_constructible_v<T>)
    {
        if (!try_push_back(base::move(val))) base::oom_abort();
    }

    void pop_back() noexcept {
        detail::debug_assert(size_ > 0);
        --size_;
        base::destroy_at(data() + size_);
    }

    void swap_remove(usize i) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        detail::debug_assert(i < size_);
        T *ptr = data();
        const usize last = size_ - 1;
        base::destroy_at(ptr + i);
        if (i != last) {
            base::relocate_at(ptr + last, ptr + i);
        }
        size_ = last;
    }

    [[nodiscard]] bool try_resize(usize n)
        requires(is_default_constructible_v<T>)
    {
        if (n < size_) {
            base::destroy_n(data() + n, size_ - n);
            size_ = n;
            return true;
        }
        if (n == size_) return true;
        if (!try_reserve(n)) return false;
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        default_construct_range(raw_slot(size_), n - size_);
        size_ = n;
        return true;
    }

    [[nodiscard]] bool try_resize(usize n, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (n < size_) {
            base::destroy_n(data() + n, size_ - n);
            size_ = n;
            return true;
        }
        if (n == size_) return true;
        T *old_data = data();
        const bool aliases = aliases_range(base::addressof(val), old_data, old_data + size_);
        const usize byte_off = aliases ? (reinterpret_cast<uptr>(base::addressof(val)) - reinterpret_cast<uptr>(old_data)) : 0;
        if (!try_reserve(n)) return false;
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        T *cur_data = raw_data();
        const T *src = aliases ? reinterpret_cast<const T *>(reinterpret_cast<uptr>(cur_data) + byte_off) : base::addressof(val);
        fill_construct_range(cur_data + size_, n - size_, *src);
        size_ = n;
        return true;
    }

    void resize(usize n)
        requires(is_default_constructible_v<T>)
    {
        if (!try_resize(n)) base::oom_abort();
    }

    void resize(usize n, const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_resize(n, val)) base::oom_abort();
    }

    void resize_for_overwrite(usize n)
        requires(is_trivially_default_constructible_v<T>)
    {
        if (n < size_) {
            base::destroy_n(data() + n, size_ - n);
            size_ = n;
            return;
        }
        if (n > cap_) reserve(n);
        if (size_ == 0 && !is_heap() && n > 0) activate_inline_storage();
        size_ = n;
    }

    void append_range(Span<const T> src)
        requires(is_copy_constructible_v<T>)
    {
        const usize n = src.size();
        if (n == 0) return;
        if (n > max_size() - size_) base::oom_abort();
        T *old_data = data();
        const bool aliases = aliases_range(src.data(), old_data, old_data + size_);
        const usize off = aliases ? static_cast<usize>(src.data() - old_data) : 0;
        reserve(size_ + n);
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        T *cur_data = raw_data();
        const T *s = aliases ? (data() + off) : src.data();
        copy_construct_range(cur_data + size_, s, n);
        size_ += n;
    }

    void assign(const T *first, const T *last)
        requires(is_copy_constructible_v<T>)
    {
        detail::debug_assert(first <= last);
        assign(Span<const T>(first, static_cast<usize>(last - first)));
    }

    void assign(Span<const T> src)
        requires(is_copy_constructible_v<T>)
    {
        const usize n = src.size();
        if (n == 0) {
            clear();
            return;
        }
        T *cur = data();
        if (aliases_range(src.data(), cur, cur + size_)) {
            if (src.data() == cur) {
                if (n < size_) {
                    base::destroy_n(cur + n, size_ - n);
                    size_ = n;
                }
                return;
            }
            SmallVec tmp = SmallVec::from_span(src);
            *this = base::move(tmp);
            return;
        }
        clear();
        reserve(n);
        if (!is_heap()) activate_inline_storage();
        copy_construct_range(raw_data(), src.data(), n);
        size_ = n;
    }

    T *insert(const T *pos, const T &val) [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return insert_impl(pos, val); }

    T *insert(const T *pos, T &&val)
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return insert_impl(pos, base::move(val)); }

    T *erase(const T *pos) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) [[clang::lifetimebound]] {
        T *ptr = data();
        detail::debug_assert(pos >= ptr && pos < ptr + size_);
        const usize idx = static_cast<usize>(pos - ptr);
        base::destroy_at(ptr + idx);
        const usize tail = size_ - idx - 1;
        if (tail > 0) {
            base::relocate_n(ptr + idx + 1, tail, ptr + idx);
        }
        --size_;
        return ptr + idx;
    }

    T *erase(const T *first, const T *last) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>)
        [[clang::lifetimebound]] {
        T *ptr = data();
        detail::debug_assert(first >= ptr && first <= last && last <= ptr + size_);
        const usize idx = static_cast<usize>(first - ptr);
        const usize count = static_cast<usize>(last - first);
        if (count == 0) return ptr + idx;
        base::destroy_n(ptr + idx, count);
        const usize tail = size_ - (idx + count);
        if (tail > 0) {
            base::relocate_n(ptr + idx + count, tail, ptr + idx);
        }
        size_ -= count;
        return ptr + idx;
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        T *ptr = data();
        usize write = 0;
        const usize n = size_;
        while (write < n && !static_cast<bool>(pred(ptr[write]))) {
            ++write;
        }
        if (write == n) return 0;
        if constexpr (is_trivially_copyable_v<T>) {
            usize read = write + 1;
            auto guard = base::make_defer([this, ptr, n, &write, &read]() noexcept {
                const usize rem = n - read;
                if (rem > 0) {
                    base::mem_move(static_cast<void *>(ptr + write), static_cast<const void *>(ptr + read), rem * sizeof(T));
                }
                size_ = write + rem;
            });
            for (; read < n; ++read) {
                if (!static_cast<bool>(pred(ptr[read]))) {
                    base::mem_move(static_cast<void *>(ptr + write), static_cast<const void *>(ptr + read), sizeof(T));
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            size_ = write;
            return removed;
        } else if constexpr (is_move_assignable_v<T>) {
            if constexpr (is_nothrow_move_assignable_v<T>) {
                usize read = write + 1;
                auto guard = base::make_defer([this, ptr, n, &write, &read]() noexcept {
                    for (; read < n; ++read) {
                        ptr[write] = base::move(ptr[read]);
                        ++write;
                    }
                    base::destroy_n(ptr + write, n - write);
                    size_ = write;
                });
                for (; read < n; ++read) {
                    if (!static_cast<bool>(pred(ptr[read]))) {
                        ptr[write] = base::move(ptr[read]);
                        ++write;
                    }
                }
                guard.dismiss();
            } else {
                for (usize read = write + 1; read < n; ++read) {
                    if (!static_cast<bool>(pred(ptr[read]))) {
                        ptr[write] = base::move(ptr[read]);
                        ++write;
                    }
                }
            }
            const usize removed = n - write;
            base::destroy_n(ptr + write, removed);
            size_ = write;
            return removed;
        } else {
            usize read = write + 1;
            auto guard = base::make_defer([this, ptr, n, &write, &read]() noexcept {
                if constexpr (is_nothrow_move_constructible_v<T>) {
                    for (; read < n; ++read) {
                        base::construct_at(ptr + write, base::move(ptr[read]));
                        base::destroy_at(ptr + read);
                        ++write;
                    }
                } else {
                    for (; read < n; ++read) {
                        base::destroy_at(ptr + read);
                    }
                }
                size_ = write;
            });
            base::destroy_at(ptr + write);
            for (; read < n; ++read) {
                if (static_cast<bool>(pred(ptr[read]))) {
                    base::destroy_at(ptr + read);
                } else {
                    base::construct_at(ptr + write, base::move(ptr[read]));
                    base::destroy_at(ptr + read);
                    ++write;
                }
            }
            guard.dismiss();
            const usize removed = n - write;
            size_ = write;
            return removed;
        }
    }

    template <class Pred>
    void retain(Pred pred) {
        base::ignore = erase_if([&pred](T &elem) { return !static_cast<bool>(pred(elem)); });
    }

    void swap(SmallVec &other) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (this == &other) return;
        const bool a_heap = is_heap();
        const bool b_heap = other.is_heap();
        if (a_heap && b_heap) {
            base::swap(storage_.heap_ptr, other.storage_.heap_ptr);
            base::swap(size_, other.size_);
            base::swap(cap_, other.cap_);
            return;
        }
        if (!a_heap && !b_heap) {
            if constexpr (TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
                alignas(T) unsigned char tmp_buf[sizeof(T) * N];
                T *tmp_raw = reinterpret_cast<T *>(tmp_buf);
                if (size_ > 0) base::relocate_n(inline_data(), size_, tmp_raw);
                if (other.size_ > 0) {
                    if (size_ == 0) activate_inline_storage();
                    base::relocate_n(other.inline_data(), other.size_, inline_data_raw());
                }
                if (size_ > 0) {
                    if (other.size_ == 0) other.activate_inline_storage();
                    base::relocate_n(__builtin_launder(tmp_raw), size_, other.inline_data_raw());
                }
                base::swap(size_, other.size_);
            } else {
                SmallVec tmp(base::move(*this));
                *this = base::move(other);
                other = base::move(tmp);
            }
            return;
        }
        if (a_heap) {
            T *hp = storage_.heap_ptr;
            const usize hc = cap_;
            const usize hs = size_;
            auto restore = base::make_defer([this, hp]() noexcept { storage_.heap_ptr = hp; });
            activate_inline_storage();
            if (other.size_ > 0) {
                relocate_from_live(other.inline_data(), other.size_, inline_data_raw());
            }
            restore.dismiss();
            size_ = other.size_;
            cap_ = N;
            other.storage_.heap_ptr = hp;
            other.size_ = hs;
            other.cap_ = hc;
        } else {
            other.swap(*this);
        }
    }

    friend bool operator==(const SmallVec &lhs, const SmallVec &rhs) {
        if (lhs.size_ != rhs.size_) return false;
        const T *a = lhs.data();
        const T *b = rhs.data();
        for (usize i = 0; i < lhs.size_; ++i) {
            if (!(a[i] == b[i])) return false;
        }
        return true;
    }

    friend bool operator!=(const SmallVec &lhs, const SmallVec &rhs) { return !(lhs == rhs); }

    friend bool operator<(const SmallVec &lhs, const SmallVec &rhs) {
        const T *a = lhs.data();
        const T *b = rhs.data();
        const usize n = lhs.size_ < rhs.size_ ? lhs.size_ : rhs.size_;
        for (usize i = 0; i < n; ++i) {
            if (a[i] < b[i]) return true;
            if (b[i] < a[i]) return false;
        }
        return lhs.size_ < rhs.size_;
    }

    friend bool operator<=(const SmallVec &lhs, const SmallVec &rhs) { return !(rhs < lhs); }

    friend bool operator>(const SmallVec &lhs, const SmallVec &rhs) { return rhs < lhs; }

    friend bool operator>=(const SmallVec &lhs, const SmallVec &rhs) { return !(lhs < rhs); }

private:
    void destroy_nonempty() noexcept {
        if (size_ > 0) {
            base::destroy_n(data(), size_);
        }
        if (is_heap()) {
            base::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
        }
    }

    static void default_construct_range(T *dst, usize n) {
        if constexpr (is_arithmetic_v<T> || is_enum_v<T> || is_pointer_v<T> || is_null_pointer_v<T>) {
            base::mem_set(dst, 0, n * sizeof(T));
        } else if constexpr (is_nothrow_default_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                base::construct_at(dst + i);
            }
        } else {
            usize i = 0;
            auto guard = base::make_defer([dst, &i]() noexcept { base::destroy_n(dst, i); });
            for (; i < n; ++i) {
                base::construct_at(dst + i);
            }
            guard.dismiss();
        }
    }

    static void fill_construct_range(T *dst, usize n, const T &val) {
        if constexpr (is_nothrow_copy_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                base::construct_at(dst + i, val);
            }
        } else {
            usize i = 0;
            auto guard = base::make_defer([dst, &i]() noexcept { base::destroy_n(dst, i); });
            for (; i < n; ++i) {
                base::construct_at(dst + i, val);
            }
            guard.dismiss();
        }
    }

    static void copy_construct_range(T *dst, const T *src, usize n) {
        if constexpr (is_trivially_copy_constructible_v<T>) {
            base::mem_copy(dst, src, n * sizeof(T));
        } else if constexpr (is_nothrow_copy_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                base::construct_at(dst + i, src[i]);
            }
        } else {
            usize i = 0;
            auto guard = base::make_defer([dst, &i]() noexcept { base::destroy_n(dst, i); });
            for (; i < n; ++i) {
                base::construct_at(dst + i, src[i]);
            }
            guard.dismiss();
        }
    }

    static void relocate_from_live(T *src, usize count, T *dst) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if constexpr (TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
            base::relocate_n(src, count, dst);
        } else {
            usize moved = 0;
            auto guard = base::make_defer([dst, &moved]() noexcept { base::destroy_n(dst, moved); });
            for (; moved < count; ++moved) {
                base::construct_at(dst + moved, base::move(src[moved]));
            }
            guard.dismiss();
            base::destroy_n(src, count);
        }
    }

    static bool aliases_range(const void *p, const T *lo_ptr, const T *hi_ptr) noexcept {
        if (!p || lo_ptr == hi_ptr) return false;
        const uptr addr = reinterpret_cast<uptr>(p);
        return addr >= reinterpret_cast<uptr>(lo_ptr) && addr < reinterpret_cast<uptr>(hi_ptr);
    }

    template <class... Args>
    static consteval bool can_use_realloc_for_args() noexcept {
        if constexpr (sizeof...(Args) == 0) {
            return true;
        } else if constexpr (sizeof...(Args) == 1) {
            return ((SameAs<remove_cvref_t<Args>, T> || is_arithmetic_v<remove_cvref_t<Args>> || is_enum_v<remove_cvref_t<Args>> ||
                     is_null_pointer_v<remove_cvref_t<Args>>) &&
                    ...);
        } else {
            return ((is_arithmetic_v<remove_cvref_t<Args>> || is_enum_v<remove_cvref_t<Args>> || is_null_pointer_v<remove_cvref_t<Args>>) &&
                    ...);
        }
    }

    template <class... Args>
    bool any_arg_aliases_buffer(const Args &...args) const noexcept {
        const T *ptr = data();
        return (aliases_range(base::addressof(args), ptr, ptr + size_) || ...);
    }

    void activate_inline_storage() noexcept { ::new (static_cast<void *>(&storage_.inline_buf), detail::PlacementTag{}) InlineBuf; }

    [[nodiscard]] T *inline_data_raw() noexcept { return reinterpret_cast<T *>(storage_.inline_buf.bytes); }

    [[nodiscard]] T *inline_slot_raw(usize i) noexcept { return inline_data_raw() + i; }

    [[nodiscard]] T *raw_data() noexcept { return is_heap() ? storage_.heap_ptr : inline_data_raw(); }

    [[nodiscard]] T *raw_slot(usize i) noexcept { return raw_data() + i; }

    [[nodiscard]] T *inline_data() noexcept {
        return size_ > 0 ? __builtin_launder(reinterpret_cast<T *>(storage_.inline_buf.bytes)) : inline_data_raw();
    }

    [[nodiscard]] const T *inline_data() const noexcept {
        return size_ > 0 ? __builtin_launder(reinterpret_cast<const T *>(storage_.inline_buf.bytes)) :
                           reinterpret_cast<const T *>(storage_.inline_buf.bytes);
    }

    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept {
        constexpr usize kMax = max_size();
        if (min_cap > kMax) return 0;
        const usize half = cap_ >> 1;
        usize grown = (half > kMax - cap_) ? kMax : (cap_ + half);
        if (grown < min_cap) grown = min_cap;
        return grown;
    }

    [[nodiscard]] bool reallocate_to(usize new_cap) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (!is_heap()) {
            void *p = base::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            T *new_data = static_cast<T *>(p);
            if constexpr (TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
                if (size_ > 0) {
                    base::relocate_n(inline_data(), size_, new_data);
                }
            } else {
                usize moved = 0;
                auto guard = base::make_defer([new_data, new_cap, &moved]() noexcept {
                    base::destroy_n(new_data, moved);
                    base::free_bytes(new_data, new_cap * sizeof(T), alignof(T));
                });
                T *src = inline_data();
                for (; moved < size_; ++moved) {
                    base::construct_at(new_data + moved, base::move(src[moved]));
                }
                guard.dismiss();
                base::destroy_n(src, size_);
            }
            storage_.heap_ptr = new_data;
            cap_ = new_cap;
            return true;
        }
        if constexpr (TriviallyRelocatable<T>) {
            void *p = base::realloc_bytes(storage_.heap_ptr, cap_ * sizeof(T), new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            storage_.heap_ptr = static_cast<T *>(p);
            cap_ = new_cap;
            return true;
        } else {
            void *p = base::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!p) return false;
            T *new_data = static_cast<T *>(p);
            if constexpr (is_nothrow_move_constructible_v<T>) {
                if (size_ > 0) {
                    base::relocate_n(storage_.heap_ptr, size_, new_data);
                }
            } else {
                usize moved = 0;
                auto guard = base::make_defer([new_data, new_cap, &moved]() noexcept {
                    base::destroy_n(new_data, moved);
                    base::free_bytes(new_data, new_cap * sizeof(T), alignof(T));
                });
                for (; moved < size_; ++moved) {
                    base::construct_at(new_data + moved, base::move(storage_.heap_ptr[moved]));
                }
                guard.dismiss();
                base::destroy_n(storage_.heap_ptr, size_);
            }
            base::free_bytes(storage_.heap_ptr, cap_ * sizeof(T), alignof(T));
            storage_.heap_ptr = new_data;
            cap_ = new_cap;
            return true;
        }
    }

    template <class... Args>
    T *emplace_back_unchecked(Args &&...args) {
        if (size_ == 0 && !is_heap()) activate_inline_storage();
        T *slot = base::construct_at(raw_slot(size_), base::forward<Args>(args)...);
        ++size_;
        return slot;
    }

    template <class U>
    T *insert_impl(const T *pos, U &&val) {
        T *cur = data();
        detail::debug_assert(pos >= cur && pos <= cur + size_);
        const usize idx = static_cast<usize>(pos - cur);
        constexpr bool kNothrowReloc = TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>;
        constexpr bool kCanStageInPlace = kNothrowReloc && (is_nothrow_constructible_v<T, U &&> || is_nothrow_move_constructible_v<T>);
        if (size_ == cap_ || (idx < size_ && !kCanStageInPlace)) {
            const usize new_cap = (size_ == cap_) ? grow_capacity(size_ + 1) : (is_heap() ? cap_ : grow_capacity(N + 1));
            if (new_cap == 0) base::oom_abort();
            void *mem = base::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!mem) base::oom_abort();
            T *new_data = static_cast<T *>(mem);
            usize prefix_moved = 0;
            usize suffix_moved = 0;
            bool slot_constructed = false;
            auto guard = base::make_defer([new_data, new_cap, idx, &prefix_moved, &suffix_moved, &slot_constructed]() noexcept {
                base::destroy_n(new_data, prefix_moved);
                if (slot_constructed) base::destroy_at(new_data + idx);
                base::destroy_n(new_data + idx + 1, suffix_moved);
                base::free_bytes(new_data, new_cap * sizeof(T), alignof(T));
            });
            base::construct_at(new_data + idx, base::forward<U>(val));
            slot_constructed = true;
            if constexpr (kNothrowReloc) {
                if (idx > 0) {
                    base::relocate_n(cur, idx, new_data);
                }
                if (idx < size_) {
                    base::relocate_n(cur + idx, size_ - idx, new_data + idx + 1);
                }
                guard.dismiss();
            } else {
                for (; prefix_moved < idx; ++prefix_moved) {
                    base::construct_at(new_data + prefix_moved, base::move(cur[prefix_moved]));
                }
                const usize suffix_len = size_ - idx;
                for (; suffix_moved < suffix_len; ++suffix_moved) {
                    base::construct_at(new_data + idx + 1 + suffix_moved, base::move(cur[idx + suffix_moved]));
                }
                guard.dismiss();
                base::destroy_n(cur, size_);
            }
            if (is_heap()) {
                base::free_bytes(cur, cap_ * sizeof(T), alignof(T));
            }
            storage_.heap_ptr = new_data;
            cap_ = new_cap;
            ++size_;
            return new_data + idx;
        }
        if (idx == size_) {
            return emplace_back_unchecked(base::forward<U>(val));
        }
        if constexpr (!is_nothrow_constructible_v<T, U &&>) {
            T staged(base::forward<U>(val));
            base::relocate_backward_n(cur + idx, size_ - idx, cur + idx + 1);
            base::construct_at(cur + idx, base::move(staged));
            ++size_;
            return cur + idx;
        } else {
            const bool tail_alias = aliases_range(base::addressof(val), cur + idx, cur + size_);
            const usize src_byte_off = tail_alias ? (reinterpret_cast<uptr>(base::addressof(val)) - reinterpret_cast<uptr>(cur)) : 0;
            base::relocate_backward_n(cur + idx, size_ - idx, cur + idx + 1);
            if (tail_alias) {
                using Ptr = conditional_t<is_lvalue_reference_v<U>, const T *, T *>;
                Ptr relocated = reinterpret_cast<Ptr>(reinterpret_cast<uptr>(cur) + src_byte_off + sizeof(T));
                if constexpr (is_lvalue_reference_v<U>) {
                    base::construct_at(cur + idx, *relocated);
                } else {
                    base::construct_at(cur + idx, base::move(*relocated));
                }
            } else {
                base::construct_at(cur + idx, base::forward<U>(val));
            }
            ++size_;
            return cur + idx;
        }
    }

    struct InlineBuf {
        alignas(T) unsigned char bytes[sizeof(T) * N];
    };

    union Storage {
        unsigned char empty_ = 0;
        InlineBuf inline_buf;
        T *heap_ptr;

        constexpr Storage() noexcept : empty_(0) {}
    };

    usize size_ = 0;
    usize cap_ = N;
    Storage storage_{};
};

template <class T, usize N>
inline void swap(SmallVec<T, N> &lhs, SmallVec<T, N> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class T, usize N>
struct IsTriviallyRelocatable<SmallVec<T, N>> : bool_constant<is_trivially_relocatable_v<T>> {};

} // namespace base
